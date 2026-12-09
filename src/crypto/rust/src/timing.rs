use std::{
    sync::{OnceLock, atomic::{AtomicU64, Ordering}},
    time::Instant,
};

static COUNTERS: [(AtomicU64, AtomicU64); 2] =
    [(AtomicU64::new(0), AtomicU64::new(0)), (AtomicU64::new(0), AtomicU64::new(0))];

pub struct Scope {
    index: usize,
    start: Option<Instant>,
}

impl Scope {
    pub fn new(index: usize) -> Self {
        static ENABLED: OnceLock<bool> = OnceLock::new();
        let enabled = *ENABLED.get_or_init(|| std::env::var("CIPHERCHAT_TIMING").is_ok_and(|v| v == "1"));
        Self { index, start: enabled.then(Instant::now) }
    }
}

impl Drop for Scope {
    fn drop(&mut self) {
        if let Some(start) = self.start {
            let (count, nanos) = &COUNTERS[self.index];
            nanos.fetch_add(start.elapsed().as_nanos() as u64, Ordering::Relaxed);
            count.fetch_add(1, Ordering::Relaxed);
        }
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn cc_timing(index: usize, nanos: *mut u64) -> u64 {
    if nanos.is_null() {
        return 0;
    }
    let Some((count, total)) = COUNTERS.get(index) else {
        return 0;
    };
    unsafe { *nanos = total.load(Ordering::Relaxed) };
    count.load(Ordering::Relaxed)
}
