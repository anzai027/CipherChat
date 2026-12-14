use libsignal_protocol::*;
use rand::{Rng, TryRngCore, rngs::OsRng};
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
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

pub fn login_message(digest: &[u8]) -> Vec<u8> {
    [b"CipherChat/device-login/v1\0".as_slice(), digest].concat()
}

fn first() -> u32 {
    1
}

#[derive(Serialize, Deserialize)]
struct Bundle {
    #[serde(default = "first", skip_serializing_if = "initial")]
    generation: u32,
    #[serde(default = "first")]
    slot: u32,
    registration: u32,
    identity: Vec<u8>,
    single: Vec<u8>,
    signed: Vec<u8>,
    signature: Vec<u8>,
    kyber: Vec<u8>,
    proof: Vec<u8>,
}

fn initial(value: &u32) -> bool { *value == 1 }

pub fn validate_bundle(data: &[u8], expected: &[u8]) -> Result<()> {
    let bundle: Bundle = serde_json::from_slice(data).map_err(|_| Error::Invalid)?;
    if bundle.generation == 0 || bundle.slot < 2 || !(1..16384).contains(&bundle.registration)
        || bundle.identity != expected || bundle.single.len() != 33
        || bundle.signed.len() != 33 || bundle.kyber.len() != 1569
        || bundle.signature.len() != 64 || bundle.proof.len() != 64
    {
        return Err(Error::Invalid);
    }
    let identity = IdentityKey::decode(expected)?;
    let single = PublicKey::deserialize(&bundle.single).map_err(|_| Error::Invalid)?;
    let signed = PublicKey::deserialize(&bundle.signed).map_err(|_| Error::Invalid)?;
    let kyber = kem::PublicKey::deserialize(&bundle.kyber)?;
    if single.serialize().as_ref() != bundle.single || signed.serialize().as_ref() != bundle.signed
        || kyber.serialize().as_ref() != bundle.kyber
        || !identity.public_key().verify_signature(&bundle.signed, &bundle.signature)
        || !identity.public_key().verify_signature(&bundle.kyber, &bundle.proof)
    {
        return Err(Error::Identity);
    }
    Ok(())
}

#[derive(Clone, PartialEq, Eq, Serialize, Deserialize)]
struct Endpoint {
    account: String,
    device: u8,
}

impl Endpoint {
    fn address(&self) -> Result<ProtocolAddress> {
        let account = Aci::parse_from_service_id_string(&self.account).ok_or(Error::Invalid)?;
        if account.service_id_string() != self.account {
            return Err(Error::Invalid);
        }
        let device = DeviceId::new(self.device).map_err(|_| Error::Invalid)?;
        Ok(ProtocolAddress::new(self.account.clone(), device))
    }

    fn key(&self) -> String {
        format!("{}:{}", self.account, self.device)
    }
}

#[derive(Clone, Default, Serialize, Deserialize)]
struct Contact {
    trusted: Option<Vec<u8>>,
    session: Option<Vec<u8>>,
}

#[derive(Clone, Serialize, Deserialize)]
pub struct State {
    version: u8,
    role: u8,
    #[serde(default)]
    local: Option<Endpoint>,
    #[serde(default)]
    remote: Option<Endpoint>,
    #[serde(default)]
    contacts: BTreeMap<String, Contact>,
    #[serde(default = "first")]
    serial: u32,
    #[serde(default)]
    retired: BTreeMap<u32, (u64, u32, Vec<u8>)>,
    #[serde(default)]
    reserve: BTreeMap<u32, (Vec<u8>, Vec<u8>)>,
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
            serial: 1,
            retired: BTreeMap::new(),
            reserve: BTreeMap::new(),
            role,
            local: None,
            remote: None,
            contacts: BTreeMap::new(),
            registration: rng.random_range(1..16384),
            identity: pair.serialize().into(),
            single: Some(PreKeyRecord::new(1.into(), &single).serialize()?),
            signed: SignedPreKeyRecord::new(1.into(), time, &signed, &signature).serialize()?,
            kyber: Some(KyberPreKeyRecord::new(1.into(), time, &kyber, &proof).serialize()?),
            trusted: None,
            session: None,
        })
    }

    fn rotate(&mut self, now: u64) -> Result<bool> {
        const DAY: u64 = 86_400_000;
        let current = SignedPreKeyRecord::deserialize(&self.signed)?;
        let birth = current.timestamp()?.epoch_millis();
        let generation = u32::from(current.id()?);
        if generation == 0 || now < birth { return Err(Error::Invalid); }
        let mut changed = false;
        if now - birth >= 7 * DAY {
            let next = generation.checked_add(1).ok_or(Error::Invalid)?;
            let pair = IdentityKeyPair::try_from(self.identity.as_slice())?;
            let mut rng = OsRng.unwrap_err();
            let keys = KeyPair::generate(&mut rng);
            let signature = pair.private_key()
                .calculate_signature(&keys.public_key.serialize(), &mut rng)
                .map_err(|_| Error::Internal)?;
            let record = SignedPreKeyRecord::new(next.into(), Timestamp::from_epoch_millis(now),
                &keys, &signature).serialize()?;
            let old = std::mem::replace(&mut self.signed, record);
            self.retired.insert(generation, (now, self.serial, old));
            changed = true;
        }
        self.retired.retain(|_, (end, last, _)| {
            if now.saturating_sub(*end) < 15 * DAY { return true; }
            self.reserve.retain(|slot, _| slot > last);
            self.single = None;
            self.kyber = None;
            changed = true;
            false
        });
        Ok(changed)
    }

    async fn store(&self) -> Result<InMemSignalProtocolStore> {
        let remote = self
            .remote
            .as_ref()
            .map(Endpoint::address)
            .unwrap_or_else(|| address(1 - self.role))?;
        let pair = IdentityKeyPair::try_from(self.identity.as_slice())?;
        let mut store = InMemSignalProtocolStore::new(pair, self.registration)?;
        if let Some(data) = &self.single {
            store
                .save_pre_key(1.into(), &PreKeyRecord::deserialize(data)?)
                .await?;
        }
        let current = SignedPreKeyRecord::deserialize(&self.signed)?;
        let mut id = u32::from(current.id()?);
        if id == 0 || self.retired.len() > 3 || self.reserve.len() > 128 ||
            self.reserve.keys().any(|slot| *slot < 2 || *slot > self.serial) {
            return Err(Error::Invalid);
        }
        let mut cutoff = self.serial;
        for (&generation, (_, last, bytes)) in self.retired.iter().rev() {
            let key = SignedPreKeyRecord::deserialize(bytes)?;
            if generation == 0 || generation.checked_add(1) != Some(id) || u32::from(key.id()?) != generation || *last > cutoff {
                return Err(Error::Invalid);
            }
            store.save_signed_pre_key(key.id()?, &key).await?;
            id = generation;
            cutoff = *last;
        }
        store.save_signed_pre_key(current.id()?, &current).await?;
        if let Some(data) = &self.kyber {
            store
                .save_kyber_pre_key(1.into(), &KyberPreKeyRecord::deserialize(data)?)
                .await?;
        }
        for (slot, (single, kyber)) in &self.reserve {
            store
                .save_pre_key((*slot).into(), &PreKeyRecord::deserialize(single)?)
                .await?;
            store
                .save_kyber_pre_key((*slot).into(), &KyberPreKeyRecord::deserialize(kyber)?)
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
        if op == 9 {
            let (local, remote): (Endpoint, Endpoint) =
                serde_json::from_slice(data).map_err(|_| Error::Invalid)?;
            local.address()?;
            remote.address()?;
            if local == remote
                || self.local.as_ref().is_some_and(|old| old != &local)
                || (self.local.is_none() && (self.session.is_some() || self.trusted.is_some()))
            {
                return Err(Error::Identity);
            }
            if self.remote.as_ref() == Some(&remote) {
                return Ok(vec![]);
            }
            if let Some(old) = &self.remote {
                if self.trusted.is_some() {
                    if self.contacts.len() >= 512 && !self.contacts.contains_key(&remote.key()) {
                        return Err(Error::Invalid);
                    }
                    self.contacts.insert(
                        old.key(),
                        Contact {
                            trusted: self.trusted.take(),
                            session: self.session.take(),
                        },
                    );
                }
            }
            let contact = self.contacts.remove(&remote.key()).unwrap_or_default();
            self.trusted = contact.trusted;
            self.session = contact.session;
            self.version = 2;
            self.local = Some(local);
            self.remote = Some(remote);
            return Ok(vec![]);
        }
        let local = self
            .local
            .as_ref()
            .map(Endpoint::address)
            .unwrap_or_else(|| address(self.role))?;
        let remote = self
            .remote
            .as_ref()
            .map(Endpoint::address)
            .unwrap_or_else(|| address(1 - self.role))?;
        let mut store = self.store().await?;
        let mut rng = OsRng.unwrap_err();
        let now = SystemTime::now();
        let pair = store.get_identity_key_pair().await?;
        match op {
            15 => {
                if !data.is_empty() { return Err(Error::Invalid); }
                let stamp = now.duration_since(UNIX_EPOCH).map_err(|_| Error::Internal)?.as_millis() as u64;
                let changed = self.rotate(stamp)?;
                let key = SignedPreKeyRecord::deserialize(&self.signed)?;
                return encode(&(changed, u32::from(key.id()?), key.timestamp()?.epoch_millis()));
            }
            1 => return Ok(pair.identity_key().serialize().into()),
            2 | 11 => {
                let slot = if op == 11 {
                    let last = self.retired.last_key_value().map_or(1, |(_, entry)| entry.1);
                    if self.reserve.keys().filter(|slot| **slot > last).count() >= 32 {
                        return Err(Error::Invalid);
                    }
                    self.serial.checked_add(1).ok_or(Error::Invalid)?
                } else {
                    1
                };
                let fresh = if op == 11 {
                    let ec = KeyPair::generate(&mut rng);
                    let kem = kem::KeyPair::generate(kem::KeyType::Kyber1024, &mut rng);
                    let signature = pair
                        .private_key()
                        .calculate_signature(&kem.public_key.serialize(), &mut rng)
                        .map_err(|_| Error::Internal)?;
                    let time = Timestamp::from_epoch_millis(
                        now.duration_since(UNIX_EPOCH)
                            .map_err(|_| Error::Internal)?
                            .as_millis() as u64,
                    );
                    Some((
                        PreKeyRecord::new(slot.into(), &ec),
                        KyberPreKeyRecord::new(slot.into(), time, &kem, &signature),
                    ))
                } else {
                    None
                };
                let (single, kyber) = match fresh {
                    Some(records) => records,
                    None => (
                        store.get_pre_key(1.into()).await?,
                        store.get_kyber_pre_key(1.into()).await?,
                    ),
                };
                let signed = SignedPreKeyRecord::deserialize(&self.signed)?;
                let generation = u32::from(signed.id()?);
                if op == 2 && generation != 1 { return Err(Error::Invalid); }
                let public = encode(&Bundle {
                    generation,
                    slot,
                    registration: self.registration,
                    identity: pair.identity_key().serialize().into(),
                    single: single.public_key()?.serialize().into(),
                    signed: signed.public_key()?.serialize().into(),
                    signature: signed.signature()?,
                    kyber: kyber.public_key()?.serialize().into(),
                    proof: kyber.signature()?,
                })?;
                if op == 11 {
                    self.reserve
                        .insert(slot, (single.serialize()?, kyber.serialize()?));
                    self.serial = slot;
                }
                return Ok(public);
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
            13 => return Ok(vec![u8::from(self.session.is_some())]),
            14 => {
                if self.remote.is_none() || !data.is_empty() {
                    return Err(Error::Invalid);
                }
                self.trusted = None;
                self.session = None;
                return Ok(vec![]);
            }
            12 => {
                if data.len() != 32 {
                    return Err(Error::Invalid);
                }
                let message = login_message(data);
                return Ok(pair
                    .private_key()
                    .calculate_signature(&message, &mut rng)
                    .map_err(|_| Error::Internal)?
                    .into());
            }
            10 | 16 | 17 => {
                let local = self.local.as_ref().ok_or(Error::Invalid)?.key();
                let remote = self.remote.as_ref().ok_or(Error::Invalid)?.key();
                let pin = IdentityKey::decode(self.trusted.as_deref().ok_or(Error::Identity)?)?;
                let fingerprint = Fingerprint::new(
                    2,
                    5200,
                    local.as_bytes(),
                    pair.identity_key(),
                    remote.as_bytes(),
                    &pin,
                )
                .map_err(|_| Error::Protocol)?;
                if op == 16 {
                    return fingerprint.scannable.serialize().map_err(|_| Error::Protocol);
                }
                if op == 17 {
                    if data.len() > 128 || !fingerprint.scannable.compare(data).map_err(|_| Error::Invalid)? {
                        return Err(Error::Identity);
                    }
                    return Ok(vec![]);
                }
                return Ok(fingerprint
                    .display_string()
                    .map_err(|_| Error::Protocol)?
                    .into_bytes());
            }
            7 => return encode(self),
            8 => {
                let restored: State = serde_json::from_slice(data).map_err(|_| Error::Invalid)?;
                if !matches!(restored.version, 1 | 2)
                    || (restored.version == 2) != restored.local.is_some()
                    || restored.role != self.role
                    || restored.local.is_some() != restored.remote.is_some()
                    || (self.local.is_some() && self.local != restored.local)
                    || restored.contacts.len() > 512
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
                        b.slot.into(),
                        PublicKey::deserialize(&b.single).map_err(|_| Error::Invalid)?,
                    )),
                    b.generation.into(),
                    PublicKey::deserialize(&b.signed).map_err(|_| Error::Invalid)?,
                    b.signature,
                    b.slot.into(),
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
                let measure = crate::timing::Scope::new(0);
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
                drop(measure);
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
                        if msg.pre_key_id().is_none()
                            || msg.pre_key_id().map(u32::from)
                                != msg.kyber_pre_key_id().map(u32::from)
                        {
                            return Err(Error::Invalid);
                        }
                        let slot = u32::from(msg.pre_key_id().ok_or(Error::Invalid)?);
                        if self.reserve.contains_key(&slot) || (slot == 1 && self.single.is_some()) {
                            let current = SignedPreKeyRecord::deserialize(&self.signed)?;
                            let expected = self.retired.iter()
                                .find(|(_, (_, last, _))| slot <= *last)
                                .map_or(u32::from(current.id()?), |(&generation, _)| generation);
                            if u32::from(msg.signed_pre_key_id()) != expected {
                                return Err(Error::Invalid);
                            }
                        }
                        CiphertextMessage::PreKeySignalMessage(msg)
                    }
                    _ => return Err(Error::Invalid),
                };
                let measure = crate::timing::Scope::new(1);
                let plain = message_decrypt(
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
                .await?;
                drop(measure);
                plain
            }
            _ => return Err(Error::Invalid),
        };
        let session = store
            .load_session(&remote)
            .await?
            .ok_or(Error::Internal)?
            .serialize()?;
        let remaining: std::collections::BTreeSet<u32> =
            store.all_pre_key_ids().copied().map(u32::from).collect();
        self.reserve.retain(|slot, _| remaining.contains(slot));
        if !remaining.contains(&1) {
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
    fn refill() {
        async {
            let mut alice = State::new(0)?;
            let mut bob = State::new(1)?;
            alice.run(3, &bob.run(1, &[]).await?).await?;
            bob.run(3, &alice.run(1, &[]).await?).await?;
            for n in 2..42u32 {
                let raw = bob.run(11, &[]).await?;
                let bundle: Bundle = serde_json::from_slice(&raw).unwrap();
                assert_eq!(bundle.slot, n);
                alice.run(4, &raw).await?;
                let msg = alice.run(5, &n.to_be_bytes()).await?;
                assert_eq!(bob.run(6, &msg).await?, n.to_be_bytes());
                assert!(bob.reserve.is_empty());
            }
            for _ in 0..32 { bob.run(11, &[]).await?; }
            assert!(bob.run(11, &[]).await.is_err());
            let birth = SignedPreKeyRecord::deserialize(&bob.signed)?.timestamp()?.epoch_millis();
            assert!(bob.rotate(birth + 7 * 86_400_000)?);
            let raw = bob.run(11, &[]).await?;
            let bundle: Bundle = serde_json::from_slice(&raw).unwrap();
            assert_eq!((bundle.generation, bundle.slot), (2, 74));
            bob.serial = u32::MAX;
            assert!(bob.run(11, &[]).await.is_err());
            Ok::<(), Error>(())
        }.now_or_never().unwrap().unwrap();
    }

    #[test]
    fn claimed_before_rotation() {
        async {
            const DAY: u64 = 86_400_000;
            let mut sender = State::new(0)?;
            let mut recipient = State::new(1)?;
            let identity = recipient.run(1, &[]).await?;
            sender.run(3, &identity).await?;
            recipient.run(3, &sender.run(1, &[]).await?).await?;
            let claimed = recipient.run(11, &[]).await?;
            let birth = SignedPreKeyRecord::deserialize(&recipient.signed)?.timestamp()?.epoch_millis();
            assert!(recipient.rotate(birth + 7 * DAY)?);
            sender.run(4, &claimed).await?;
            let first = sender.run(5, b"delayed").await?;
            let saved = recipient.run(7, &[]).await?;
            recipient.run(8, &saved).await?;
            assert!(recipient.rotate(birth + 21 * DAY)?);
            assert_eq!(recipient.run(6, &first).await?, b"delayed");
            assert!(recipient.run(6, &first).await.is_err());
            assert_eq!(identity, recipient.run(1, &[]).await?);
            assert!(recipient.rotate(birth + 90 * DAY)?);
            assert!(recipient.rotate(birth + DAY).is_err());
            Ok::<(), Error>(())
        }.now_or_never().unwrap().unwrap();
    }

    #[test]
    fn rotation() {
        async {
            const DAY: u64 = 86_400_000;
            let mut alice = State::new(0)?;
            let mut bob = State::new(1)?;
            let mut legacy = serde_json::to_value(&bob).unwrap();
            legacy.as_object_mut().unwrap().remove("retired");
            bob.run(8, &encode(&legacy)?).await?;
            let identity = bob.run(1, &[]).await?;
            alice.run(3, &identity).await?;
            bob.run(3, &alice.run(1, &[]).await?).await?;
            let first = bob.run(11, &[]).await?;
            alice.run(4, &first).await?;
            let delayed = alice.run(5, b"old").await?;
            let birth = SignedPreKeyRecord::deserialize(&bob.signed)?.timestamp()?.epoch_millis();
            assert!(!bob.rotate(birth + 7 * DAY - 1)?);
            assert!(bob.rotate(birth + 7 * DAY)?);
            assert!(bob.rotate(birth).is_err());
            let saved = bob.run(7, &[]).await?;
            let mut expired = State::new(1)?;
            expired.run(8, &saved).await?;
            expired.rotate(birth + 22 * DAY)?;
            assert!(expired.run(6, &delayed).await.is_err());
            bob.run(8, &saved).await?;
            assert_eq!(identity, bob.run(1, &[]).await?);
            assert_eq!(bob.run(6, &delayed).await?, b"old");
            let reply = bob.run(5, b"reply").await?;
            assert_eq!(alice.run(6, &reply).await?, b"reply");
            let new = bob.run(11, &[]).await?;
            validate_bundle(&new, &identity)?;
            alice.run(4, &new).await?;
            assert_eq!(bob.run(6, &alice.run(5, b"new").await?).await?, b"new");
            Ok::<(), Error>(())
        }.now_or_never().unwrap().unwrap();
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
