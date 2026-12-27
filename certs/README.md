# Committed test key fixtures

The JSON files in this directory are RSA-2048 test keys committed so the
signed module and certificate fixtures are reproducible. They are **not**
production trust anchors. Anyone with this repository can sign material that
the recorded test kernels accept, and the tests demonstrate the verification
mechanism rather than supply-chain authenticity.

| File | Key id | Use |
| --- | ---: | --- |
| `m25-test-key.json` | 1 | M25 module-signature boot anchor; root of the M36 test certificate chain; input to the per-build M45 revocation fixture generator |
| `m31-test-key.json` | 2 | M31 key-rotation and revocation fixture and `/bin/m31module`; intermediate issuer of the M36 test certificate chain |

Both keys use RSA-2048 with public exponent 65537 and RSASSA-PKCS1-v1_5 with
SHA-256.

Other fixture keys are generated per build under the ignored `build/` tree and
are never committed:

- M36 leaf (id 3), short-window (id 4), and grandchild (id 5) keys, with their
  certificate chain rooted at the M25 key and issued through the M31 key.
- M45 per-build evidence key (id 100), module keys (ids 6 and 7), and
  alternate signing key (id 101).
- M34/M46 Secure Boot test keys and the throwaway M46 production-hierarchy keys
  created by `tools/make-prod-key-hierarchy.sh`.

The production Secure Boot anchor is supplied by the operator through
`SECUREBOOT_KEY_DIR/release.crt` and is never committed. Private key material
must stay under the ignored `build/` tree; only public moduli, fingerprints,
certificates, signatures, and signed fixtures may be tracked.
