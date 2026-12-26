mod state;
mod timing;

use futures_util::FutureExt;
use state::{Error, LIMIT, State};
use std::{
    panic::{AssertUnwindSafe, catch_unwind},
    ptr, slice,
};

pub struct Engine {
    state: State,
    failed: bool,
}

#[repr(C)]
pub struct Buffer {
    data: *mut u8,
    size: usize,
}

fn guard(work: impl FnOnce() -> state::Result<()>) -> i32 {
    match catch_unwind(AssertUnwindSafe(work)) {
        Ok(Ok(())) => 0,
        Ok(Err(error)) => error as i32,
        Err(_) => Error::Internal as i32,
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn cc_create(role: u8, out: *mut *mut Engine) -> i32 {
    if out.is_null() {
        return Error::Invalid as i32;
    }
    unsafe {
        *out = ptr::null_mut();
    }
    guard(|| {
        let state = State::new(role)?;
        unsafe {
            *out = Box::into_raw(Box::new(Engine {
                state,
                failed: false,
            }));
        }
        Ok(())
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn cc_call(
    engine: *mut Engine,
    op: u32,
    input: *const u8,
    size: usize,
    out: *mut Buffer,
) -> i32 {
    if out.is_null() {
        return Error::Invalid as i32;
    }
    unsafe {
        *out = Buffer {
            data: ptr::null_mut(),
            size: 0,
        };
    }
    if engine.is_null() || size > LIMIT || (size != 0 && input.is_null()) {
        return Error::Invalid as i32;
    }
    let engine = unsafe { &mut *engine };
    if engine.failed {
        return Error::Internal as i32;
    }
    let code = guard(|| {
        #[cfg(test)]
        if op == 255 {
            panic!("test");
        }
        if !(1..=17).contains(&op) {
            return Err(Error::Invalid);
        }
        let data = if size == 0 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(input, size) }
        };
        let bytes = engine
            .state
            .run(op, data)
            .now_or_never()
            .ok_or(Error::Internal)??;
        if !bytes.is_empty() {
            let bytes = bytes.into_boxed_slice();
            unsafe {
                *out = Buffer {
                    size: bytes.len(),
                    data: Box::into_raw(bytes) as *mut u8,
                };
            }
        }
        Ok(())
    });
    if code == Error::Internal as i32 {
        engine.failed = true;
    }
    code
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn cc_verify(key: *const u8, digest: *const u8, signature: *const u8) -> i32 {
    if key.is_null() || digest.is_null() || signature.is_null() {
        return Error::Invalid as i32;
    }
    guard(|| {
        let key =
            libsignal_protocol::IdentityKey::decode(unsafe { slice::from_raw_parts(key, 33) })?;
        let message = state::login_message(unsafe { slice::from_raw_parts(digest, 32) });
        if !key
            .public_key()
            .verify_signature(&message, unsafe { slice::from_raw_parts(signature, 64) })
        {
            return Err(Error::Identity);
        }
        Ok(())
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn cc_validate_bundle(key: *const u8, data: *const u8, size: usize) -> i32 {
    if key.is_null() || data.is_null() || size == 0 || size > 16384 {
        return Error::Invalid as i32;
    }
    guard(|| state::validate_bundle(
        unsafe { slice::from_raw_parts(data, size) }, unsafe { slice::from_raw_parts(key, 33) },
    ))
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn cc_release(out: *mut Buffer) {
    if let Some(out) = unsafe { out.as_mut() } {
        if !out.data.is_null() {
            let mut bytes =
                unsafe { Box::from_raw(ptr::slice_from_raw_parts_mut(out.data, out.size)) };
            use zeroize::Zeroize;
            bytes.zeroize();
            out.data = ptr::null_mut();
            out.size = 0;
        }
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn cc_destroy(engine: *mut Engine) {
    if !engine.is_null() {
        unsafe {
            drop(Box::from_raw(engine));
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn boundaries() {
        unsafe {
            assert_eq!(cc_create(0, ptr::null_mut()), 1);
            let mut handle = ptr::null_mut();
            assert_eq!(cc_create(2, &mut handle), 1);
            assert!(handle.is_null());
            for _ in 0..8 {
                assert_eq!(cc_create(0, &mut handle), 0);
                let mut out = Buffer {
                    data: ptr::null_mut(),
                    size: 0,
                };
                assert_eq!(cc_call(handle, 1, ptr::null(), 1, &mut out), 1);
                assert_eq!(cc_call(handle, 1, ptr::null(), LIMIT + 1, &mut out), 1);
                assert_eq!(cc_call(handle, 1, ptr::null(), 0, &mut out), 0);
                cc_release(&mut out);
                cc_release(&mut out);
                assert_eq!(cc_call(handle, 255, ptr::null(), 0, &mut out), 5);
                assert_eq!(cc_call(handle, 1, ptr::null(), 0, &mut out), 5);
                assert!(out.data.is_null());
                assert_eq!(out.size, 0);
                cc_destroy(handle);
            }
        }
    }
}
