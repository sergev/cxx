#!/usr/bin/env python3
# Writes tests/identities.cpp: certificates and keys for the tests of both sides. Needs OpenSSL.
#
#   packages/tls/tests/make-identities.py
import os
import pathlib
import subprocess
import tempfile

target = pathlib.Path(__file__).resolve().parent / "identities.cpp"
os.chdir(tempfile.mkdtemp())


def openssl(*arguments):
    subprocess.run(["openssl", *arguments], stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)


def make(name, curve, issuer, extensions):
    openssl("genpkey", "-algorithm", "EC", "-pkeyopt", f"ec_paramgen_curve:{curve}", "-out", f"{name}.key")
    openssl("req", "-new", "-key", f"{name}.key", "-subj", f"/CN={name}", "-out", f"{name}.csr")
    with open(f"{name}.ext", "w") as file:
        file.write(extensions)
    signer = ["-key", f"{name}.key"] if issuer == name else ["-CA", f"{issuer}.pem", "-CAkey", f"{issuer}.key"]
    openssl("x509", "-req", "-in", f"{name}.csr", *signer, "-extfile", f"{name}.ext", "-days", "36500", "-out", f"{name}.pem")


make("root", "P-256", "root", "basicConstraints=critical,CA:TRUE\n")
make("middle", "P-384", "root", "basicConstraints=critical,CA:TRUE\n")
make("first", "P-256", "middle", "subjectAltName=DNS:first.example,DNS:*.many.example\n")
make("second", "P-384", "middle", "subjectAltName=DNS:second.example,IP:127.0.0.1\n")
text = ("// Written by make-identities.py. The keys are only for these tests.\nimport core;\n\n")
read = lambda *names: "".join(pathlib.Path(name).read_text() for name in names)
for name, data in [("root", read("root.pem")), ("first_chain", read("first.pem", "middle.pem")), ("first_key", read("first.key")),
                   ("second_chain", read("second.pem", "middle.pem")), ("second_key", read("second.key"))]:
    text += f'core::Str {name}_pem() {{\n    return R"({data})";\n}}\n\n'
target.write_text(text.rstrip() + "\n")
