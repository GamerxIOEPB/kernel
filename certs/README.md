# M25 module-signing test key

`m25-test-key.json` is an RSA-2048 key pair used only to sign the M25 module
fixtures. It is committed deliberately so the signed ET_REL modules are
byte-for-byte reproducible, and it is not a production trust anchor. Anyone
with this repository can sign a module that the recorded test kernel accepts;
the M25 claim is signature-verification mechanism evidence, not supply-chain
authenticity.

- Key id: 1
- Algorithm: RSA-2048 PKCS#1 v1.5 with SHA-256
- SHA-256(modulus, big-endian): `f79e1d4f438de3644c8631c582b3b3ae3496f309b1de5db5b46e103257aa81f5`

The public modulus and fingerprint are embedded in
`include/kernel/module_signature_key.h`. `tools/sign-module.py` appends the
320-byte trailer to each module at build time. Key provisioning, rotation,
revocation, multiple trusted keys, and a real secure-boot chain are deferred
and not claimed.
