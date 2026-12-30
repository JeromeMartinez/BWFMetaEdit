#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="c2pa_timestamp"

. ${script_path}/c2pa_helpers.sh

original="${test}/original.wav"
generate make - "${original}"

# Local timestamp authority, with its own root CA
cat >> "${test}/openssl.cnf" <<'EOF'
[timestamp]
basicConstraints=critical,CA:FALSE
keyUsage=critical,digitalSignature
extendedKeyUsage=critical,timeStamping
subjectKeyIdentifier=hash
authorityKeyIdentifier=keyid
[tsa]
default_tsa=tsa_config
[tsa_config]
serial=tsa.serial
crypto_device=builtin
signer_cert=tsa.pem
certs=tsa_ca.pem
signer_key=tsa.key
signer_digest=sha256
default_policy=1.2.3.4
digests=sha256,sha384,sha512
ess_cert_id_alg=sha256
EOF
(
    set -e
    cd "${test}"
    for name in tsa_ca tsa ; do
        openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out "${name}.key"
    done
    openssl req -x509 -new -key tsa_ca.key -config openssl.cnf -extensions ca -subj "/O=BWF MetaEdit tests/CN=Timestamp root" -days 30 -out tsa_ca.pem
    openssl req -new -key tsa.key -config openssl.cnf -subj "/O=BWF MetaEdit tests/CN=Timestamp" -out tsa.csr
    openssl x509 -req -in tsa.csr -CA tsa_ca.pem -CAkey tsa_ca.key -set_serial 2 -days 30 -extfile openssl.cnf -extensions timestamp -out tsa.pem
) >/dev/null 2>&1 || fatal "internal" "openssl command failed"
cat > "${test}/tsa.py" <<'EOF'
import http.server, os, subprocess
class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        with open('request.txt', 'a') as f:
            f.write(self.path)
        self.send_error(404)
    def do_POST(self):
        with open('request.tsq', 'wb') as f:
            f.write(self.rfile.read(int(self.headers['Content-Length'])))
        subprocess.run(['openssl', 'ts', '-reply', '-config', 'openssl.cnf', '-queryfile', 'request.tsq', '-out', 'reply.tsr'], check=True)
        with open('reply.tsr', 'rb') as f:
            reply = f.read()
        self.send_response(200)
        self.send_header('Content-Type', 'application/timestamp-reply')
        self.send_header('Content-Length', str(len(reply)))
        self.end_headers()
        self.wfile.write(reply)
server = http.server.HTTPServer(('127.0.0.1', 0), Handler)
with open('port.tmp', 'w') as f:
    f.write(str(server.server_port))
os.rename('port.tmp', 'port')
server.serve_forever()
EOF
(cd "${test}" && exec python3 tsa.py) >/dev/null 2>&1 &
tsa_pid=${!}
trap 'kill ${tsa_pid} 2>/dev/null' EXIT
for i in $(seq 100) ; do
    [ -e "${test}/port" ] && break
    sleep 0.1
done
[ -e "${test}/port" ] || fatal "internal" "timestamp authority not started"

# Status codes of the active manifest
expect_code() {
    python3 - "${2}.C2PA.json" "${3}" <<'EOF' || error "${test}/${1}" "status code ${3} not found"
import json, sys
results = json.load(open(sys.argv[1], encoding='utf-8'))['manifests'][0]['validationResults']
sys.exit(sys.argv[2] not in [i['code'] for l in ('success', 'informational', 'failure') for i in results.get(l, [])])
EOF
}

trust_list="--C2PA-Trust-List=${test}/ca.pem"
tsa_trust_list="--C2PA-TSA-Trust-List=${test}/tsa_ca.pem"
certificate="--C2PA-Sign --C2PA-Sign-Certificate=${test}/signer.pem --C2PA-Sign-Algorithm=es256 --C2PA-Sign-TA-URL=http://127.0.0.1:$(<"${test}/port")/"
echo "openssl dgst -sha256 -sign ${test}/signer.key" > "${test}/sign.sh"

for mode in key command sidecar ; do
    options="--C2PA-Sign-Key=${test}/signer.key"
    [ "${mode}" == "command" ] && options="--C2PA-Sign-Command=${test}/sign.sh"
    [ "${mode}" == "sidecar" ] && options+=" --C2PA-Sign-Sidecar"
    testfile="${test}/${mode}.wav"
    cp "${original}" "${testfile}"
    chmod +x "${test}/sign.sh"
    expect_success "${mode}" -v ${certificate} ${options} "${testfile}"
    contains "there is no timestamp" "${cmd_stderr}" && error "${test}/${mode}" "timestamp not detected: ${cmd_stderr}"

    # timestamp authority in its trust list
    expect_success "${mode}/trusted" ${trust_list} ${tsa_trust_list} --out-C2PA-history --out-C2PA-json "${testfile}"
    contains ",Signer (BWF MetaEdit tests),20[^,]*Z,Trusted," "${cmd_stdout}" || error "${test}/${mode}" "no signature date in the history: ${cmd_stdout}"
    expect_code "${mode}/trusted" "${testfile}" "signingCredential.trusted"
    expect_code "${mode}/trusted" "${testfile}" "timeStamp.trusted"

    # timestamp authority not in the trust list, the signature is still trusted as the signer certificate is not expired
    rm "${testfile}.C2PA.json"
    expect_success "${mode}/untrusted" ${trust_list} --out-C2PA-history --out-C2PA-json "${testfile}"
    contains ",20[^,]*Z (timestamp not trusted),Trusted," "${cmd_stdout}" || error "${test}/${mode}" "no signature date in the history: ${cmd_stdout}"
    expect_code "${mode}/untrusted" "${testfile}" "signingCredential.trusted"
    expect_code "${mode}/untrusted" "${testfile}" "timeStamp.untrusted"
done

# no timestamp, with and without modification of the metadata
cp "${original}" "${test}/none.wav"
for option in --IART=artist "" ; do
    expect_success "none" -v ${certificate} --C2PA-Sign-TA-URL= --C2PA-Sign-Key="${test}/signer.key" ${option} "${test}/none.wav"
    expect_stderr "none" "there is no timestamp in the signature"
done

# no request to a host which is in the content of the file. The result of the signature depends on the version of the library
python3 - "${original}" "${test}/remote.wav" "http://127.0.0.1:$(<"${test}/port")/remote.c2pa" <<'EOF'
import struct, sys
xmp = f'''<x:xmpmeta xmlns:x="adobe:ns:meta/"><rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#"><rdf:Description
 rdf:about="" xmlns:dcterms="http://purl.org/dc/terms/" dcterms:provenance="{sys.argv[3]}"/></rdf:RDF></x:xmpmeta>'''.encode()
xmp += b' ' * (len(xmp) % 2)
b = open(sys.argv[1], 'rb').read() + b'XMP ' + struct.pack('<I', len(xmp)) + xmp
open(sys.argv[2], 'wb').write(b[:4] + struct.pack('<I', len(b) - 8) + b[8:])
EOF
run_bwfmetaedit --C2PA-Verify --out-tech "${test}/remote.wav"
run_bwfmetaedit ${certificate} --C2PA-Sign-TA-URL= --C2PA-Sign-Key="${test}/signer.key" "${test}/remote.wav"
[ ! -e "${test}/request.txt" ] || error "${test}/remote" "request to a host which is in the content of the file"

# not a list of certificates
for option in --C2PA-Trust-List --C2PA-TSA-Trust-List --C2PA-User-Anchors ; do
    expect_failure "invalid" ${option}="${test}/manifest.json" --C2PA-Verify "${testfile}"
    expect_stderr "invalid" "Unable to read certificates in PEM format"
done

rm -fr "${test}"

exit ${status}
