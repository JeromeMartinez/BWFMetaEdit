#!/usr/bin/env bash

# Common part of C2PA tests, "test" must be set to the name of the test

skip() {
    echo "SKIP: ${test}, ${1}" >&${fd}
    exit 77
}

bwfmetaedit --help | grep -q -e "--C2PA-Verify" || skip "C2PA support is not enabled"
bwfmetaedit --c2pa-sign-algorithm=es256 2>&1 | grep -q "C2PA support is not available" && skip "C2PA library not found"
command -v python3 >/dev/null 2>&1 || skip "python3 not found"
command -v openssl >/dev/null 2>&1 || skip "openssl not found"

mkdir "${test}" || fatal "internal" "mkdir failed"

# C2PA column of the technical metadata
c2pa_status() {
    echo "${cmd_stdout}" | python3 -c 'import csv, sys; r = list(csv.reader(sys.stdin)); print(r[1][r[0].index("C2PA")])'
}

expect_status() {
    local value="$(c2pa_status)"
    [ "${value}" == "${2}" ] || error "${test}/${1}" "status is '${value}' instead of '${2}'"
}

# Test certificates
cat > "${test}/openssl.cnf" <<'EOF'
[req]
distinguished_name=dn
prompt=no
[dn]
O=BWF MetaEdit tests
CN=BWF MetaEdit tests
[ca]
basicConstraints=critical,CA:TRUE
keyUsage=critical,keyCertSign,cRLSign
subjectKeyIdentifier=hash
[signer]
basicConstraints=critical,CA:FALSE
keyUsage=critical,digitalSignature
extendedKeyUsage=emailProtection
subjectKeyIdentifier=hash
authorityKeyIdentifier=keyid
EOF

# Root CA and certificate issued by it. Arguments: names of the files, name and extensions of the certificate
generate_certificates() {
    (
        set -e
        cd "${test}"
        for name in "${1}" "${2}" ; do
            openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out "${name}.key"
        done
        openssl req -x509 -new -key "${1}.key" -config openssl.cnf -extensions ca -subj "/O=BWF MetaEdit tests/CN=${3} root" -days 30 -out "${1}.pem"
        openssl req -new -key "${2}.key" -config openssl.cnf -subj "/O=BWF MetaEdit tests/CN=${3}" -out "${2}.csr"
        openssl x509 -req -in "${2}.csr" -CA "${1}.pem" -CAkey "${1}.key" -set_serial 2 -days 30 -extfile openssl.cnf -extensions "${4}" -out "${2}.pem"
    ) >/dev/null 2>&1 || fatal "internal" "openssl command failed"
}
generate_certificates ca signer "Signer" signer

cat > "${test}/manifest.json" <<'EOF'
{"title":"C2PA_test","assertions":[{"label":"c2pa.actions","data":{"actions":[{"action":"c2pa.created","digitalSourceType":"http://cv.iptc.org/newscodes/digitalsourcetype/digitalCapture"}]}}]}
EOF

# Test files generator
cat > "${test}/c2pa.py" <<'EOF'
import struct, sys

def chunk(cid, payload):
    return cid + struct.pack('<I', len(payload)) + payload + (b'\0' if len(payload) % 2 else b'')

def find(b, wanted):
    pos = 12
    while pos + 8 <= len(b):
        size = struct.unpack('<I', b[pos+4:pos+8])[0]
        if b[pos:pos+4] == wanted:
            return pos, size
        pos += 8 + size + (size & 1)
    sys.exit('chunk not found')

command, source, dest = sys.argv[1:]
if command == 'chunks': # list of chunks with their digest, without the C2PA chunk and the metadata
    import hashlib
    b = open(source, 'rb').read()
    pos = 12
    count = 0
    with open(dest, 'w') as f:
        while pos + 8 <= len(b):
            size = struct.unpack('<I', b[pos+4:pos+8])[0]
            if b[pos:pos+4] == b'C2PA':
                count += 1
            elif b[pos:pos+4] not in (b'LIST', b'bext', b'JUNK', b'FLLR'):
                print(b[pos:pos+4], size, hashlib.md5(b[pos+8:pos+8+size]).hexdigest(), file=f)
            pos += 8 + size + (size & 1)
    if pos != len(b) or struct.unpack('<I', b[4:8])[0] != len(b) - 8:
        sys.exit('invalid file structure')
    print(count)
    sys.exit()
if command == 'make':
    body = b'WAVE' + chunk(b'fmt ', struct.pack('<HHIIHH', 1, 1, 48000, 96000, 2, 16)) + chunk(b'data', bytes((i * 7) & 0xFF for i in range(96000)))
    b = b'RIFF' + struct.pack('<I', len(body)) + body
else:
    b = bytearray(open(source, 'rb').read())
    if command == 'tamper': # one bit of audio
        b[find(b, b'data')[0] + 1000] ^= 1
    elif command == 'extra': # unknown chunk with an odd size, before the audio
        pos = find(b, b'data')[0]
        b[pos:pos] = chunk(b'tEsT', b'unknown')
        b[4:8] = struct.pack('<I', len(b) - 8)
    elif command == 'damage': # manifest not readable
        pos = find(b, b'C2PA')[0] + 8
        b[pos:pos+52] = bytes(52)
    else: # RF64 or BW64
        pos, size = find(b, b'data')
        b[pos+4:pos+8] = b'\xFF' * 4
        ds64 = chunk(b'ds64', struct.pack('<QQQI', len(b) - 8 + 36, size, 0, 0))
        b = command.encode() + b'\xFF' * 4 + b'WAVE' + ds64 + b[12:]
open(dest, 'wb').write(b)
EOF
generate() {
    python3 "${test}/c2pa.py" "${1}" "${2}" "${3}" || fatal "internal" "python3 command failed"
}

sign="--C2PA-Sign-Manifest=${test}/manifest.json --C2PA-Sign-Certificate=${test}/signer.pem --C2PA-Sign-Key=${test}/signer.key --C2PA-Sign-Algorithm=es256"
anchors="--C2PA-User-Anchors=${test}/ca.pem"

# Run with a readable message in case of unexpected result. The first argument is the name of the check
expect_success() {
    local name="${1}" ; shift
    run_bwfmetaedit "$@" || error "${test}/${name}" "command failed: ${cmd_stderr}"
}

expect_failure() {
    local name="${1}" ; shift
    run_bwfmetaedit "$@" && error "${test}/${name}" "command succeeded"
}

expect_stderr() {
    contains "${2}" "${cmd_stderr}" || error "${test}/${1}" "message '${2}' not displayed: ${cmd_stderr}"
}

expect_same() {
    cmp -s "${2}" "${3}" || error "${test}/${1}" "file modified"
    [ ! -e "${3}.c2pasign.tmp" ] || error "${test}/${1}" "temporary file not removed"
}

expect_trusted() {
    expect_success "${1}/verify" --C2PA-Verify ${anchors} --out-tech "${2}"
    expect_status "${1}/verify" "Trusted"
}

# Content of the manifests, checked by the Python code in stdin: "m" is the list of manifests (newest first),
# "created" is what is attributed to the signer and "gathered" is what is not
expect_manifest() {
    run_bwfmetaedit --out-C2PA-json "${2}"
    cat > "${test}/check.py" <<'EOF'
import json, sys
m = json.load(open(sys.argv[1], encoding='utf-8'))["manifests"]
def assertions(i): return m[i]["assertions"]
def actions(i, label="c2pa.actions.v2"): return [a["action"] for a in assertions(i)[label]["actions"]]
def parameters(i, j): # specific to BWF MetaEdit
    p = assertions(i)["c2pa.actions.v2"]["actions"][j].get("parameters", {})
    return {k.split(".")[-1]: v for k, v in p.items() if k.startswith("net.mediaarea.bwfmetaedit.")}
def claim(i): return m[i]["claim.v2"]
def created(i): return sorted(a["url"].split("/")[-1] for a in claim(i)["created_assertions"])
def gathered(i): return sorted(a["url"].split("/")[-1] for a in claim(i).get("gathered_assertions", []))
EOF
    cat >> "${test}/check.py"
    local message
    message="$(python3 "${test}/check.py" "${2}.C2PA.json" 2>&1)" || error "${test}/${1}" "unexpected manifest content: ${message}"
}
