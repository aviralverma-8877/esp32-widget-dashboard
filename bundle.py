"""Regenerate roots.bin with Python, certifi and cryptography."""
import struct
from pathlib import Path
import certifi
from cryptography import x509
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

roots = x509.load_pem_x509_certificates(Path(certifi.where()).read_bytes())
pairs = sorted((r.subject.public_bytes(), r.public_key().public_bytes(
    Encoding.DER, PublicFormat.SubjectPublicKeyInfo)) for r in roots)
with open("roots.bin", "wb") as out:
    out.write(struct.pack(">H", len(pairs)))
    for name, key in pairs:
        out.write(struct.pack(">HH", len(name), len(key)) + name + key)
