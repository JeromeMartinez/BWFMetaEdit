#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="c2pa_sign"
. ${script_path}/c2pa_helpers.sh

original="${test}/original.wav"
generate make - "${original}"
signed="${test}/signed.wav"
cp "${original}" "${signed}"
expect_success "sign" ${sign} "${signed}"

# algorithms
while read algorithm options ; do
    (
        set -e
        openssl genpkey ${options} -out "${test}/${algorithm}.key"
        openssl req -new -key "${test}/${algorithm}.key" -config "${test}/openssl.cnf" -subj "/O=BWF MetaEdit tests/CN=${algorithm}" -out "${test}/${algorithm}.csr"
        openssl x509 -req -in "${test}/${algorithm}.csr" -CA "${test}/ca.pem" -CAkey "${test}/ca.key" -set_serial 3 -days 30 -extfile "${test}/openssl.cnf" -extensions signer -out "${test}/${algorithm}.pem"
    ) >/dev/null 2>&1 || fatal "internal" "openssl command failed"
    testfile="${test}/algorithm_${algorithm}.wav"
    cp "${original}" "${testfile}"
    expect_success "algorithm/${algorithm}" --C2PA-Sign-Manifest="${test}/manifest.json" --C2PA-Sign-Certificate="${test}/${algorithm}.pem" --C2PA-Sign-Key="${test}/${algorithm}.key" --C2PA-Sign-Algorithm=${algorithm} "${testfile}"
    expect_trusted "algorithm/${algorithm}" "${testfile}"
done <<'EOF'
es384 -algorithm EC -pkeyopt ec_paramgen_curve:P-384
es512 -algorithm EC -pkeyopt ec_paramgen_curve:P-521
ps256 -algorithm RSA -pkeyopt rsa_keygen_bits:2048
ed25519 -algorithm ED25519
EOF

# invalid requests, with a metadata change at the same time: the file must not be changed
echo '{"title":' > "${test}/truncated.json"
echo '[]' > "${test}/array.json"
echo '{"assertions":"text"}' > "${test}/assertions.json"
echo '{"ingredients":{}}' > "${test}/ingredients.json"
testfile="${test}/invalid.wav"
cp "${original}" "${testfile}"
credentials="--C2PA-Sign-Certificate=${test}/signer.pem --C2PA-Sign-Key=${test}/signer.key --C2PA-Sign-Algorithm=es256"
for manifest in truncated array assertions ingredients missing ; do
    expect_failure "invalid/${manifest}" ${credentials} --C2PA-Sign-Manifest="${test}/${manifest}.json" --IART="other" "${testfile}"
    expect_same "invalid/${manifest}" "${original}" "${testfile}"
done
for option in Certificate Key Algorithm ; do
    expect_failure "missing/${option}" $(echo "${sign}" | sed "s/--C2PA-Sign-${option}=[^ ]*//") --IART="other" "${testfile}"
    expect_same "missing/${option}" "${original}" "${testfile}"
done
expect_failure "invalid/option" --C2PA-Sign-Unknown ${credentials} --IART="other" "${testfile}"
expect_same "invalid/option" "${original}" "${testfile}"
expect_failure "invalid/not-requested" ${credentials} --IART="other" "${testfile}"
expect_stderr "invalid/not-requested" "signature is not requested"
expect_same "invalid/not-requested" "${original}" "${testfile}"
expect_failure "invalid/algorithm" ${sign} --C2PA-Sign-Algorithm=unknown --IART="other" "${testfile}"
expect_same "invalid/algorithm" "${original}" "${testfile}"
expect_failure "invalid/other-algorithm" ${sign} --C2PA-Sign-Algorithm=es384 --IART="other" "${testfile}"
expect_same "invalid/other-algorithm" "${original}" "${testfile}"
for option in "" --IART="other" ; do
    expect_failure "invalid/other-key${option}" ${sign} --C2PA-Sign-Key=${test}/ca.key ${option} "${testfile}"
    expect_stderr "invalid/other-key${option}" "C2PA signing failed, the file is not modified"
    expect_same "invalid/other-key${option}" "${original}" "${testfile}"
done

# hash algorithm, the default one is used again for the next signature
testfile="${test}/hash.wav"
for algorithm in sha256 SHA384 sha512 "" ; do
    for option in "" --C2PA-Sign-Sidecar ; do
        cp "${original}" "${testfile}"
        rm -f "${testfile%.wav}.c2pa"
        expect_success "hash/${algorithm}${option}" ${sign} ${algorithm:+--C2PA-Sign-Hash=${algorithm}} ${option} "${testfile}"
        expect_success "hash/${algorithm}${option}/verify" --C2PA-Verify ${anchors} --out-tech "${testfile}"
        expect_status "hash/${algorithm}${option}/verify" "Trusted${option:+ (external manifest)}"
        expect_manifest "hash/${algorithm}${option}" "${testfile}" <<EOF
expected = "${algorithm}".lower() or "sha256"
assert claim(0)["alg"] == expected, claim(0)["alg"]
assert assertions(0)["c2pa.hash.data"]["alg"] == expected, assertions(0)["c2pa.hash.data"]
EOF
    done
done
echo '{"hash_alg":"sha384"}' > "${test}/hash.json"
rm -f "${testfile%.wav}.c2pa"
expect_success "hash/manifest" ${sign} --C2PA-Sign-Hash=sha512 --C2PA-Sign-Manifest="${test}/hash.json" "${testfile}"
expect_manifest "hash/manifest" "${testfile}" <<EOF
assert claim(0)["alg"] == "sha384", claim(0)["alg"]
EOF
expect_failure "hash/invalid" ${sign} --C2PA-Sign-Hash=md5 --IART="other" "${testfile}"
expect_stderr "hash/invalid" "the hash algorithm md5 is unknown"

# timestamp authority not reachable: known only after the write if there is one, the file must be valid, without signature
testfile="${test}/timestamp.wav"
cp "${original}" "${testfile}"
expect_failure "timestamp/not-modified" ${sign} --C2PA-Sign-TA-URL=http://127.0.0.1:9/ "${testfile}"
expect_stderr "timestamp/not-modified" "C2PA signing failed, the file is not modified"
expect_same "timestamp/not-modified" "${original}" "${testfile}"
expect_failure "timestamp" ${sign} --C2PA-Sign-TA-URL=http://127.0.0.1:9/ --IART="other" "${testfile}"
expect_stderr "timestamp" "C2PA signing failed, the file is modified but not signed"
[ ! -e "${testfile}.c2pasign.tmp" ] || error "${test}/timestamp" "temporary file not removed"
expect_success "timestamp" --out-tech "${testfile}"
expect_status "timestamp" "No"

# private key used by a command, called once if the file is not modified, else twice. Spaces in the option
testfile="${test}/command.wav"
cat > "${test}/command.sh" <<EOF
echo call >> "${test}/calls"
exec openssl dgst -sha256 -sign "\${1}"
EOF
sign_command() { # name, count of calls, command, other options
    local name="${1}" ; local count="${2}" ; local command="${3}" ; shift 3
    cp "${original}" "${testfile}"
    : > "${test}/calls"
    LC_ALL=C.UTF-8 bwfmetaedit --C2PA-Sign --C2PA-Sign-Certificate="${test}/signer.pem" --C2PA-Sign-Algorithm=es256 --C2PA-Sign-Command="${command}" "$@" "${testfile}" >/dev/null 2>"${test}/stderr"
    local result=$?
    [ "$(wc -l < "${test}/calls")" -eq "${count}" ] || error "${test}/command/${name}" "unexpected count of calls: $(wc -l < "${test}/calls")"
    return ${result}
}
sign_command "signed" 1 "sh ${test}/command.sh ${test}/signer.key" || error "${test}/command/signed" "command failed: $(cat "${test}/stderr")"
expect_trusted "command/signed" "${testfile}"
sign_command "modified" 2 "sh ${test}/command.sh ${test}/signer.key" --IART=artist || error "${test}/command/modified" "command failed: $(cat "${test}/stderr")"
expect_trusted "command/modified" "${testfile}"
sign_command "failure" 1 "sh ${test}/command.sh ${test}/signer.key ; exit 3" --IART=artist && error "${test}/command/failure" "command succeeded"
grep -q "the file is not modified: the signing command failed (exit code 3)" "${test}/stderr" || error "${test}/command/failure" "reason not displayed: $(cat "${test}/stderr")"
expect_same "command/failure" "${original}" "${testfile}"
sign_command "other-key" 1 "sh ${test}/command.sh ${test}/ca.key" --IART=artist && error "${test}/command/other-key" "command succeeded"
expect_same "command/other-key" "${original}" "${testfile}"
sign_command "no-output" 0 "true" --IART=artist && error "${test}/command/no-output" "command succeeded"
expect_same "command/no-output" "${original}" "${testfile}"

# --reject-c2pa also rejects a new signature
testfile="${test}/reject.wav"
cp "${signed}" "${testfile}"
expect_failure "reject" --reject-c2pa ${sign} "${testfile}"
expect_same "reject" "${signed}" "${testfile}"

# other chunks and audio are kept, only one C2PA chunk after several signatures
generate extra "${original}" "${test}/chunks.wav"
generate chunks "${test}/chunks.wav" "${test}/chunks.before" >/dev/null
for artist in a bb ccc ; do
    expect_success "chunks/${artist}" ${sign} --IART="${artist}" --Description="${artist}" "${test}/chunks.wav"
    [ "$(generate chunks "${test}/chunks.wav" "${test}/chunks.after")" == "1" ] || error "${test}/chunks/${artist}" "invalid file or unexpected count of C2PA chunks"
    cmp -s "${test}/chunks.before" "${test}/chunks.after" || error "${test}/chunks/${artist}" "chunks modified"
    expect_trusted "chunks/${artist}" "${test}/chunks.wav"
done
grep -q "tEsT" "${test}/chunks.after" || error "${test}/chunks" "unknown chunk not kept"

# file name with spaces and non-ASCII characters (not through run_bwfmetaedit, which splits arguments)
testfile="${test}/é à ü.wav"
cp "${original}" "${testfile}"
LC_ALL=C.UTF-8 bwfmetaedit ${sign} "${testfile}" >/dev/null 2>&1 || error "${test}/name" "signing failed"
LC_ALL=C.UTF-8 bwfmetaedit --C2PA-Verify ${anchors} "${testfile}" >/dev/null 2>&1 || error "${test}/name" "verification failed"

# several files, one of them can not be signed: stop at the first error, except if requested
generate RF64 "${original}" "${test}/several2.bak"
for option in "" --continue-errors ; do
    cp "${original}" "${test}/several1.wav"
    cp "${test}/several2.bak" "${test}/several2.wav"
    cp "${original}" "${test}/several3.wav"
    run_bwfmetaedit ${option} ${sign} "${test}/several1.wav" "${test}/several2.wav" "${test}/several3.wav"
    expect_stderr "several${option}" "not supported by the C2PA library"
    expect_trusted "several${option}/1" "${test}/several1.wav"
    expect_same "several${option}/2" "${test}/several2.bak" "${test}/several2.wav"
    if [ -n "${option}" ] ; then
        expect_trusted "several${option}/3" "${test}/several3.wav"
    else
        expect_same "several/3" "${original}" "${test}/several3.wav"
    fi
done

# RF64 and BW64 converted to RIFF at the same time
for format in RF64 BW64 ; do
    testfile="${test}/revert_${format}.wav"
    generate ${format} "${original}" "${testfile}"
    expect_success "revert/${format}" --revert-to-riff ${sign} --IART="other" "${testfile}"
    expect_trusted "revert/${format}" "${testfile}"
done

# permissions and symbolic links are kept, with the signature only and with a metadata change at the same time
for option in "" --IART=other ; do
    for mode in 640 600 ; do
        testfile="${test}/permissions.wav"
        rm -f "${testfile}" "${test}/link.wav"
        cp "${original}" "${testfile}"
        chmod ${mode} "${testfile}"
        ln -s permissions.wav "${test}/link.wav"
        expected="$(ls -l "${testfile}" | cut -c1-10)"
        for name in permissions link ; do
            expect_success "${name}/${mode}${option}" ${sign} ${option} "${test}/${name}.wav"
            [ "$(ls -l "${testfile}" | cut -c1-10)" == "${expected}" ] || error "${test}/${name}/${mode}${option}" "permissions modified"
            [ -L "${test}/link.wav" ] || error "${test}/${name}/${mode}${option}" "link replaced by a file"
            expect_trusted "${name}/${mode}${option}" "${testfile}"
        done
        cp "${original}" "${testfile}" # keeps the permissions, only the link is signed
        expect_success "target/${mode}${option}" ${sign} ${option} "${test}/link.wav"
        expect_trusted "target/${mode}${option}" "${testfile}"
    done
done
[ -z "$(find "${test}" -name '*.tmp')" ] || error "${test}/permissions" "temporary file not removed"

# trust list: several files, alone or with user anchors, content not readable as certificates
(
    set -e
    openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out "${test}/other.key"
    openssl req -x509 -new -key "${test}/other.key" -config "${test}/openssl.cnf" -extensions ca -subj "/O=BWF MetaEdit tests/CN=Other" -days 30 -out "${test}/other.pem"
) >/dev/null 2>&1 || fatal "internal" "openssl command failed"
expect_failure "trust-list/other" --C2PA-Verify --C2PA-Trust-List="${test}/other.pem" --out-tech "${signed}"
expect_status "trust-list/other" "Valid (signer not trusted)"
expect_success "trust-list/several" --C2PA-Verify --C2PA-Trust-List="${test}/other.pem" --C2PA-Trust-List="${test}/ca.pem" --out-tech "${signed}"
expect_status "trust-list/several" "Trusted"
expect_success "trust-list/anchors" --C2PA-Verify --C2PA-Trust-List="${test}/other.pem" ${anchors} --out-tech "${signed}"
expect_status "trust-list/anchors" "Trusted"
expect_failure "trust-list/invalid" --C2PA-Verify --C2PA-Trust-List="${test}/manifest.json" "${signed}"
expect_stderr "trust-list/invalid" "Unable to read certificates in PEM format"

rm -fr "${test}"

exit ${status}
