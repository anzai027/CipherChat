use libsignal_protocol::*;
use rand::{Rng, TryRngCore, rngs::OsRng};
use serde::{Deserialize, Serialize};
use std::time::{SystemTime, UNIX_EPOCH};

pub const LIMIT: usize = 4 * 1024 * 1024;
pub type Result<T> = std::result::Result<T, Error>;

#[derive(Clone, Copy, Debug)]
#[repr(i32)]
pub enum Error {
    Invalid = 1,
    Identity,
    Duplicate,
    Protocol,
    Internal,
}

impl From<SignalProtocolError> for Error {
    fn from(error: SignalProtocolError) -> Self {
        match error {
            SignalProtocolError::UntrustedIdentity(_) => Self::Identity,
            SignalProtocolError::DuplicatedMessage(..) => Self::Duplicate,
            _ => Self::Protocol,
        }
    }
}

fn encode(value: &impl Serialize) -> Result<Vec<u8>> {
    let data = serde_json::to_vec(value).map_err(|_| Error::Internal)?;
    if data.len() > LIMIT {
        return Err(Error::Invalid);
    }
    Ok(data)
}

#[derive(Serialize, Deserialize)]
struct Bundle {
    registration: u32,
    identity: Vec<u8>,
    single: Vec<u8>,
    signed: Vec<u8>,
    signature: Vec<u8>,
    kyber: Vec<u8>,
    proof: Vec<u8>,
}

#[derive(Clone, Serialize, Deserialize)]
pub struct State {
    version: u8,
    role: u8,
    registration: u32,
    identity: Vec<u8>,
    single: Option<Vec<u8>>,
    signed: Vec<u8>,
    kyber: Option<Vec<u8>>,
    trusted: Option<Vec<u8>>,
    session: Option<Vec<u8>>,
}

fn address(role: u8) -> Result<ProtocolAddress> {
    if role > 1 {
        return Err(Error::Invalid);
    }
    let name = format!("00000000-0000-4000-8000-00000000000{role}");
    Ok(ProtocolAddress::new(name, DeviceId::new(1).unwrap()))
}

impl State {
    pub fn new(role: u8) -> Result<Self> {
        address(role)?;
        let mut rng = OsRng.unwrap_err();
        let pair = IdentityKeyPair::generate(&mut rng);
        let single = KeyPair::generate(&mut rng);
        let signed = KeyPair::generate(&mut rng);
        let kyber = kem::KeyPair::generate(kem::KeyType::Kyber1024, &mut rng);
        let time = Timestamp::from_epoch_millis(
            SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .map_err(|_| Error::Internal)?
                .as_millis() as u64,
        );
        let signature = pair
            .private_key()
            .calculate_signature(&signed.public_key.serialize(), &mut rng)
            .map_err(|_| Error::Internal)?;
        let proof = pair
            .private_key()
            .calculate_signature(&kyber.public_key.serialize(), &mut rng)
            .map_err(|_| Error::Internal)?;
        Ok(Self {
            version: 1,
            role,
            registration: rng.random_range(1..16384),
            identity: pair.serialize().into(),
            single: Some(PreKeyRecord::new(1.into(), &single).serialize()?),
            signed: SignedPreKeyRecord::new(1.into(), time, &signed, &signature).serialize()?,
            kyber: Some(KyberPreKeyRecord::new(1.into(), time, &kyber, &proof).serialize()?),
            trusted: None,
            session: None,
        })
    }

    async fn store(&self) -> Result<InMemSignalProtocolStore> {
        let remote = address(1 - self.role)?;
        let pair = IdentityKeyPair::try_from(self.identity.as_slice())?;
        let mut store = InMemSignalProtocolStore::new(pair, self.registration)?;
        if let Some(data) = &self.single {
            store
                .save_pre_key(1.into(), &PreKeyRecord::deserialize(data)?)
                .await?;
        }
        store
            .save_signed_pre_key(1.into(), &SignedPreKeyRecord::deserialize(&self.signed)?)
            .await?;
        if let Some(data) = &self.kyber {
            store
                .save_kyber_pre_key(1.into(), &KyberPreKeyRecord::deserialize(data)?)
                .await?;
        }
        if let Some(key) = &self.trusted {
            store
                .save_identity(&remote, &IdentityKey::decode(key)?)
                .await?;
        }
        if let Some(data) = &self.session {
            store
                .store_session(&remote, &SessionRecord::deserialize(data)?)
                .await?;
        }
        Ok(store)
    }

    pub async fn run(&mut self, op: u32, data: &[u8]) -> Result<Vec<u8>> {
        let local = address(self.role)?;
        let remote = address(1 - self.role)?;
        let mut store = self.store().await?;
        let mut rng = OsRng.unwrap_err();
        let now = SystemTime::now();
        let pair = store.get_identity_key_pair().await?;
        match op {
            1 => return Ok(pair.identity_key().serialize().into()),
            2 => {
                let single = store.get_pre_key(1.into()).await?;
                let signed = store.get_signed_pre_key(1.into()).await?;
                let kyber = store.get_kyber_pre_key(1.into()).await?;
                return encode(&Bundle {
                    registration: self.registration,
                    identity: pair.identity_key().serialize().into(),
                    single: single.public_key()?.serialize().into(),
                    signed: signed.public_key()?.serialize().into(),
                    signature: signed.signature()?,
                    kyber: kyber.public_key()?.serialize().into(),
                    proof: kyber.signature()?,
                });
            }
            3 => {
                let key = IdentityKey::decode(data)?;
                if self
                    .trusted
                    .as_deref()
                    .is_some_and(|old| old != key.serialize().as_ref())
                {
                    return Err(Error::Identity);
                }
                self.trusted = Some(key.serialize().into());
                return Ok(vec![]);
            }
            7 => return encode(self),
            8 => {
                let restored: State = serde_json::from_slice(data).map_err(|_| Error::Invalid)?;
                if restored.version != 1
                    || restored.role != self.role
                    || restored.single.is_some() != restored.kyber.is_some()
                    || (restored.session.is_some() && restored.trusted.is_none())
                {
                    return Err(Error::Invalid);
                }
                restored.store().await?;
                *self = restored;
                return Ok(vec![]);
            }
            _ => {}
        }
        let pin = self.trusted.as_deref().ok_or(Error::Identity)?;
        let result = match op {
            4 => {
                let b: Bundle = serde_json::from_slice(data).map_err(|_| Error::Invalid)?;
                if pin != b.identity {
                    return Err(Error::Identity);
                }
                let bundle = PreKeyBundle::new(
                    b.registration,
                    remote.device_id(),
                    Some((
                        1.into(),
                        PublicKey::deserialize(&b.single).map_err(|_| Error::Invalid)?,
                    )),
                    1.into(),
                    PublicKey::deserialize(&b.signed).map_err(|_| Error::Invalid)?,
                    b.signature,
                    1.into(),
                    kem::PublicKey::deserialize(&b.kyber)?,
                    b.proof,
                    IdentityKey::decode(pin)?,
                )?;
                initiate_session(
                    &remote,
                    &local,
                    &mut store.session_store,
                    &mut store.identity_store,
                    &bundle,
                    now,
                    &mut rng,
                )
                .await?;
                vec![]
            }
            5 => {
                if data.len() > LIMIT / 4 {
                    return Err(Error::Invalid);
                }
                let message = message_encrypt(
                    data,
                    &remote,
                    &local,
                    &mut store.session_store,
                    &mut store.identity_store,
                    now,
                    &mut rng,
                )
                .await?;
                let mut bytes = vec![message.message_type() as u8];
                bytes.extend_from_slice(message.serialize());
                bytes
            }
            6 => {
                let (kind, body) = data.split_first().ok_or(Error::Invalid)?;
                let message = match kind {
                    2 => CiphertextMessage::SignalMessage(SignalMessage::try_from(body)?),
                    3 => {
                        let msg = PreKeySignalMessage::try_from(body)?;
                        if msg.identity_key().serialize().as_ref() != pin {
                            return Err(Error::Identity);
                        }
                        if msg.pre_key_id().is_none() {
                            return Err(Error::Invalid);
                        }
                        CiphertextMessage::PreKeySignalMessage(msg)
                    }
                    _ => return Err(Error::Invalid),
                };
                message_decrypt(
                    &message,
                    &remote,
                    &local,
                    &mut store.session_store,
                    &mut store.identity_store,
                    &mut store.pre_key_store,
                    &store.signed_pre_key_store,
                    &mut store.kyber_pre_key_store,
                    &mut rng,
                )
                .await?
            }
            _ => return Err(Error::Invalid),
        };
        let session = store
            .load_session(&remote)
            .await?
            .ok_or(Error::Internal)?
            .serialize()?;
        if store.all_pre_key_ids().next().is_none() {
            self.single = None;
            self.kyber = None;
        }
        self.session = Some(session);
        Ok(result)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use futures_util::FutureExt;
    use prost::Message;

    fn epoch(state: &State) -> u64 {
        let record = SessionRecord::deserialize(state.session.as_ref().unwrap()).unwrap();
        let bytes = record.current_pq_state().unwrap();
        let state = spqr::proto::pq_ratchet::PqRatchetState::decode(bytes.as_slice()).unwrap();
        state.chain.unwrap().current_epoch
    }

    #[test]
    fn protocol_evidence() {
        async {
            let mut alice = State::new(0)?;
            let mut bob = State::new(1)?;
            let a = alice.run(1, &[]).await?;
            let b = bob.run(1, &[]).await?;
            alice.run(3, &b).await?;
            bob.run(3, &a).await?;
            alice.run(4, &bob.run(2, &[]).await?).await?;
            let first = alice.run(5, b"a").await?;
            let pre = PreKeySignalMessage::try_from(&first[1..])?;
            assert!(pre.kyber_pre_key_id().is_some() && pre.kyber_ciphertext().is_some());
            let initial = *pre.message().sender_ratchet_key();
            assert_eq!(bob.run(6, &first).await?, b"a");
            let start = (epoch(&alice), epoch(&bob));
            let mut changed = false;
            for _ in 0..256 {
                let reply = bob.run(5, b"b").await?;
                assert_eq!(alice.run(6, &reply).await?, b"b");
                let next = alice.run(5, b"a").await?;
                let msg = SignalMessage::try_from(&next[1..])?;
                changed |= msg.sender_ratchet_key() != &initial;
                assert!(!msg.pq_ratchet().is_empty());
                assert_eq!(bob.run(6, &next).await?, b"a");
                if changed && epoch(&alice) > start.0 && epoch(&bob) > start.1 {
                    return Ok(());
                }
            }
            Err(Error::Protocol)
        }
        .now_or_never()
        .unwrap()
        .unwrap();
    }
}
