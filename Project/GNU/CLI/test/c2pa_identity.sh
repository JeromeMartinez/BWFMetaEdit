#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="c2pa_identity"

. ${script_path}/c2pa_helpers.sh

original="${test}/original.wav"
generate make - "${original}"

# Organization, with its own root CA
cat >> "${test}/openssl.cnf" <<'EOF'
[identity]
basicConstraints=critical,CA:FALSE
keyUsage=critical,digitalSignature
extendedKeyUsage=1.3.6.1.5.5.7.3.36
subjectKeyIdentifier=hash
authorityKeyIdentifier=keyid
EOF
generate_certificates identity_ca identity "Archive" identity
identity="--C2PA-Sign-Identity-Certificate=${test}/identity.pem --C2PA-Sign-Identity-Algorithm=es256"
identity_key="--C2PA-Sign-Identity-Key=${test}/identity.key"
identity_list="--C2PA-Identity-Trust-List=${test}/identity_ca.pem"
certificate="--C2PA-Sign --C2PA-Sign-Certificate=${test}/signer.pem --C2PA-Sign-Algorithm=es256"
for name in signer identity ; do
    echo "openssl dgst -sha256 -sign ${test}/${name}.key" > "${test}/${name}.sh"
    chmod +x "${test}/${name}.sh"
done

# Status and history of a file. Arguments: name of the check, file, role
check() {
    local external=
    [ -e "${2%.wav}.c2pa" ] && external="external manifest"
    expect_success "${1}/list" --C2PA-Verify ${anchors} ${identity_list} --out-tech "${2}"
    expect_status "${1}/list" "Trusted${external:+ (${external})}"
    expect_success "${1}/history" ${anchors} ${identity_list} --out-C2PA-history "${2}"
    contains ",Signer (BWF MetaEdit tests),\"\?Archive (BWF MetaEdit tests)${3}\"\?,,Trusted," "${cmd_stdout}" || error "${test}/${1}" "no identity in the history: ${cmd_stdout}"

    # no list: warning
    expect_success "${1}/no_list" -v --C2PA-Verify --C2PA-Trust-List="${test}/ca.pem" --out-tech "${2}"
    expect_status "${1}/no_list" "Trusted (identity not trusted${external:+, ${external}})"
    expect_stderr "${1}/no_list" "C2PA validation warning, code: [^ ]* url: [^ ]*cawg.identity "
    expect_success "${1}/no_list" --C2PA-Trust-List="${test}/ca.pem" --out-C2PA-history "${2}"
    contains "Archive (BWF MetaEdit tests)${3} (not trusted)" "${cmd_stdout}" || error "${test}/${1}" "no status of the identity in the history: ${cmd_stdout}"

    # not in the list: error
    expect_failure "${1}/other_list" --C2PA-Verify --C2PA-Trust-List="${test}/ca.pem" --C2PA-Identity-Trust-List="${test}/ca.pem" "${2}"
    expect_stderr "${1}/other_list" "C2PA validation failure, code: [^ ]* url: [^ ]*cawg.identity "
}

# private keys or commands, in the file or in an external manifest, with or without modification of the metadata
for mode in key command sidecar ; do
    testfile="${test}/${mode}.wav"
    cp "${original}" "${testfile}"
    options="--C2PA-Sign-Key=${test}/signer.key ${identity_key}"
    [ "${mode}" == "command" ] && options="--C2PA-Sign-Command=${test}/signer.sh --C2PA-Sign-Identity-Command=${test}/identity.sh"
    [ "${mode}" == "sidecar" ] && options+=" --C2PA-Sign-Sidecar"
    expect_success "${mode}" ${certificate} ${options} ${identity} "${testfile}"
    check "${mode}" "${testfile}" ""
    expect_success "${mode}/modified" ${certificate} ${options} ${identity} --C2PA-Sign-Identity-Role=publisher --IART=artist --C2PA-Sign-Metadata --C2PA-Sign-Action=c2pa.enhanced "${testfile}"
    check "${mode}/modified" "${testfile}" ", publisher"
    expect_manifest "${mode}/modified" "${testfile}" <<'EOF'
assert len(m) == 2
for i in range(2):
    # confirmed by the organization, but not created by the signer
    assert "cawg.identity" in gathered(i) and "cawg.identity" not in created(i)
    payload = assertions(i)["cawg.identity"]["signer_payload"]
    assert payload["sig_type"] == "cawg.x509.cose"
    assert payload.get("role", []) == ([] if i else ["cawg.publisher"])
    # everything is confirmed
    referenced = sorted(a["url"].split("/")[-1] for a in payload["referenced_assertions"])
    assert referenced == sorted(set(created(i) + gathered(i)) - {"cawg.identity"}), referenced
assert "c2pa.actions.v2__1" in gathered(0) and "cawg.metadata" in gathered(0) and "c2pa.ingredient.v3" in created(0)
EOF
done

# assertions and ingredients of a signing manifest
testfile="${test}/manifest.wav"
cp "${original}" "${testfile}"
cat > "${test}/manifest2.json" <<'EOF'
{"assertions":[
{"label":"c2pa.actions","data":{"actions":[{"action":"c2pa.created","digitalSourceType":"http://cv.iptc.org/newscodes/digitalsourcetype/digitalCapture"}]}},
{"label":"org.example.note","data":{"text":"first"}},{"label":"org.example.note","data":{"text":"second"}}],
"ingredients":[{"title":"1.wav","format":"audio/wav","relationship":"inputTo"},{"title":"2.wav","format":"audio/wav","relationship":"inputTo"}]}
EOF
expect_success "manifest" ${sign} --C2PA-Sign-Manifest="${test}/manifest2.json" ${identity} ${identity_key} "${testfile}"
check "manifest" "${testfile}" ""
expect_manifest "manifest" "${testfile}" <<'EOF'
referenced = sorted(a["url"].split("/")[-1] for a in assertions(0)["cawg.identity"]["signer_payload"]["referenced_assertions"])
assert referenced == ["c2pa.actions.v2", "c2pa.hash.data", "c2pa.ingredient.v3", "c2pa.ingredient.v3__1", "org.example.note", "org.example.note__1"], referenced
EOF

# identity which is not signed by the owner of the certificate (the first signature is only a check, before the file is modified)
testfile="${test}/forged.wav"
cp "${original}" "${testfile}"
cat > "${test}/forged.sh" <<EOF
key="${test}/identity.key"
[ -e "${test}/forged.called" ] && key="${test}/signer.key"
touch "${test}/forged.called"
openssl dgst -sha256 -sign "\${key}"
EOF
chmod +x "${test}/forged.sh"
sign_valid="${certificate} --C2PA-Sign-Key=${test}/signer.key ${identity} ${identity_key}"
sign_forged="${certificate} --C2PA-Sign-Key=${test}/signer.key ${identity} --C2PA-Sign-Identity-Command=${test}/forged.sh"

# Arguments: name of the check, status, issue, status of the identity of each manifest in the history
check_forged() {
    for list in "" ${identity_list} ; do
        expect_failure "${1}${list}" --C2PA-Verify ${anchors} ${list} --out-tech "${testfile}"
        expect_status "${1}${list}" "Trusted (${2})"
        expect_stderr "${1}${list}" "${3}"
    done
    run_bwfmetaedit ${anchors} ${identity_list} --out-C2PA-history "${testfile}"
    local history="$(echo "${cmd_stdout}" | python3 -c 'import csv, sys; print([i["Identity"].replace("Archive (BWF MetaEdit tests)", "archive") for i in csv.DictReader(sys.stdin)])')"
    [ "${history}" == "${4}" ] || error "${test}/${1}" "status of the identities in the history is ${history} instead of ${4}"
}
expect_success "forged" ${sign_forged} "${testfile}"
check_forged "forged" "identity not valid" "the signature of an identity (cawg.identity) is not valid" "['archive (not valid)']"

# each manifest has its own identity
expect_success "forged/previous" ${sign_valid} "${testfile}"
check_forged "forged/previous" "identity of a previous manifest not valid" "the signature of an identity (cawg.identity of the previous manifest [^ ]*) is not valid" "['archive (not valid)', 'archive']"
cp "${original}" "${testfile}"
rm "${test}/forged.called"
expect_success "forged/valid" ${sign_valid} "${testfile}"
expect_success "forged/last" ${sign_forged} "${testfile}"
check_forged "forged/last" "identity not valid" "the signature of an identity (cawg.identity) is not valid" "['archive', 'archive (not valid)']"

# issues, the file is not modified
testfile="${test}/issue.wav"
cp "${original}" "${testfile}"
issue() {
    for option in --IART=artist "" ; do
        expect_failure "${1}${option}" ${sign} ${option} "${@:3}" "${testfile}"
        expect_stderr "${1}${option}" "${2}"
        expect_same "${1}${option}" "${original}" "${testfile}"
    done
}
issue "no_key" "missing algorithm, certificate or private key of the identity" ${identity}
issue "no_algorithm" "missing algorithm, certificate or private key of the identity" --C2PA-Sign-Identity-Certificate="${test}/identity.pem" ${identity_key}
issue "no_certificate" "missing algorithm, certificate or private key of the identity" ${identity_key}
issue "role_only" "missing algorithm, certificate or private key of the identity" --C2PA-Sign-Identity-Role=publisher
issue "role" "the role archivist of the identity is unknown" ${identity} ${identity_key} --C2PA-Sign-Identity-Role=archivist
issue "algorithm" "C2PA signing, unable to create the signer" ${identity} ${identity_key} --C2PA-Sign-Identity-Algorithm=es999
issue "no_file" "Unable to read the C2PA identity certificate" --C2PA-Sign-Identity-Certificate="${test}/none.pem"
issue "other_key" "the identity is not valid" ${identity} --C2PA-Sign-Identity-Key="${test}/signer.key"
issue "other_certificate" "the identity is not valid" ${identity} ${identity_key} --C2PA-Sign-Identity-Certificate="${test}/manifest.json"
echo "exit 3" > "${test}/fail.sh"
chmod +x "${test}/fail.sh"
issue "command" "the signing command failed (exit code 3)" ${identity} --C2PA-Sign-Identity-Command="${test}/fail.sh"

# specific role
expect_success "specific" ${sign} ${identity} ${identity_key} --C2PA-Sign-Identity-Role=org.example.archive "${testfile}"
check "specific" "${testfile}" ", org.example.archive"

rm -fr "${test}"

exit ${status}
