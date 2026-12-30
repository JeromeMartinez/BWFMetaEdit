#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="c2pa_sidecar"

. ${script_path}/c2pa_helpers.sh

credentials="--C2PA-Sign-Certificate=${test}/signer.pem --C2PA-Sign-Key=${test}/signer.key --C2PA-Sign-Algorithm=es256"
sign_default="--C2PA-Sign ${credentials}"
sidecar="${sign_default} --C2PA-Sign-Sidecar"
original="${test}/original.wav"
generate make - "${original}"

# trusted, with the manifest in the external file
expect_external() {
    expect_success "${1}/verify" --C2PA-Verify ${anchors} --out-tech "${2}"
    expect_status "${1}/verify" "Trusted (external manifest)"
}

# only the external manifest is written, the file may be read only
file="${test}/file.wav"
cp "${original}" "${file}"
touch -t 202001020304 "${file}"
chmod 440 "${file}"
expect_success "sign" ${sidecar} "${file}"
expect_same "sign" "${original}" "${file}"
[ -z "$(find "${file}" -newermt '2020-01-03')" ] || error "${test}/sign" "file written"
[ -n "$(find "${test}/file.c2pa" -perm 640)" ] || error "${test}/sign" "permissions of the external manifest are $(ls -l "${test}/file.c2pa")"
[ ! -e "${test}/file.c2pa.tmp" ] || error "${test}/sign" "temporary file not removed"
run_bwfmetaedit --out-tech "${file}"
expect_status "status" "Yes (external manifest)"
expect_external "sign" "${file}"
run_bwfmetaedit --C2PA-Verify --out-tech "${file}"
expect_status "untrusted" "Valid (signer not trusted, external manifest)"
expect_manifest "sign" "${file}" <<'EOF'
assert len(m) == 1
assert actions(0) == ["c2pa.opened"], actions(0)
assert created(0) == ["c2pa.actions.v2", "c2pa.hash.data", "c2pa.ingredient.v3"], created(0)
assert claim(0)["dc:title"] == "file.wav", claim(0)
EOF

# metadata modified at the same time, the previous manifest is kept as history
chmod 640 "${file}"
expect_success "history" ${sidecar} --IART="artist" "${file}"
expect_external "history" "${file}"
run_bwfmetaedit --out-core "${file}"
contains "artist" "${cmd_stdout}" || error "${test}/history" "metadata not written"
grep -q "C2PA" "${file}" && error "${test}/history" "manifest written in the file"
expect_manifest "history" "${file}" <<'EOF'
assert len(m) == 2
assert actions(0) == ["c2pa.opened", "c2pa.edited.metadata"], actions(0)
assert parameters(0, 1)["modifiedFields"] == ["IART"], parameters(0, 1)
results = assertions(0)["c2pa.ingredient.v3"]["validationResults"]["activeManifest"]
assert "assertion.dataHash.match" in [r["code"] for r in results["success"]], results
EOF

# modification without signing again: refused if requested, else visible, including in the history of the next signature
cp "${file}" "${test}/modified.ref"
run_bwfmetaedit --reject-c2pa --IART="other" "${file}"
check_failure || error "${test}/reject" "modification accepted"
expect_same "reject" "${test}/modified.ref" "${file}"
run_bwfmetaedit --IART="other" "${file}"
run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${file}"
check_failure || error "${test}/modified" "verification succeeded"
expect_status "modified" "Invalid (external manifest)"
expect_stderr "modified" "assertion.dataHash.mismatch"
expect_success "modified/sign" ${sidecar} "${file}"
expect_external "modified/sign" "${file}"
expect_manifest "modified/sign" "${file}" <<'EOF'
assert len(m) == 3
results = assertions(0)["c2pa.ingredient.v3"]["validationResults"]["activeManifest"]
assert "assertion.dataHash.mismatch" in [r["code"] for r in results["failure"]], results
EOF

# RF64 and BW64, without and with metadata modification, then converted to RIFF with the manifest in the file
for format in RF64 BW64 ; do
    testfile="${test}/${format}.wav"
    generate ${format} "${original}" "${testfile}"
    cp "${testfile}" "${testfile}.ref"
    expect_success "${format}" ${sidecar} "${testfile}"
    expect_same "${format}" "${testfile}.ref" "${testfile}"
    expect_external "${format}" "${testfile}"
    expect_success "${format}/history" ${sidecar} --IART="artist" "${testfile}"
    expect_external "${format}/history" "${testfile}"
    [ "$(head -c 4 "${testfile}")" == "${format}" ] || error "${test}/${format}/history" "file format modified"
    expect_manifest "${format}/history" "${testfile}" <<'EOF'
assert len(m) == 2
assert actions(0) == ["c2pa.opened", "c2pa.edited.metadata"], actions(0)
EOF
    expect_success "${format}/converted" ${sign_default} --revert-to-riff "${testfile}"
    expect_trusted "${format}/converted" "${testfile}"
    expect_manifest "${format}/converted" "${testfile}" <<'EOF'
assert len(m) == 3
assert actions(0) == ["c2pa.opened", "c2pa.repackaged"], actions(0)
EOF
done

# manifest in the external file, then in the file: the external manifest is not used anymore, it is not modified
cp "${original}" "${test}/moved.wav"
expect_success "moved" ${sidecar} "${test}/moved.wav"
cp "${test}/moved.c2pa" "${test}/moved.ref"
run_bwfmetaedit -v ${sign_default} "${test}/moved.wav"
expect_stderr "moved" "the external manifest ${test}/moved.c2pa does not match the file anymore"
expect_trusted "moved" "${test}/moved.wav"
expect_manifest "moved" "${test}/moved.wav" <<'EOF'
assert len(m) == 2
EOF
expect_same "moved" "${test}/moved.ref" "${test}/moved.c2pa"

# manifest in the file, then in the external file: only if the one in the file is removed, because it would be the only one used
cp "${original}" "${test}/embedded.wav"
expect_success "embedded" ${sign_default} "${test}/embedded.wav"
cp "${test}/embedded.wav" "${test}/embedded.ref"
expect_failure "embedded/refused" ${sidecar} "${test}/embedded.wav"
expect_stderr "embedded/refused" "there is already a manifest in the file"
expect_same "embedded/refused" "${test}/embedded.ref" "${test}/embedded.wav"
[ ! -e "${test}/embedded.c2pa" ] || error "${test}/embedded/refused" "external manifest written"
expect_success "embedded/removed" ${sidecar} --remove-chunks=C2PA "${test}/embedded.wav"
expect_external "embedded/removed" "${test}/embedded.wav"
expect_manifest "embedded/removed" "${test}/embedded.wav" <<'EOF'
assert len(m) == 2
assert actions(0) == ["c2pa.opened", "c2pa.edited.metadata"], actions(0)
assert parameters(0, 1)["removedChunks"] == ["C2PA"], parameters(0, 1)
EOF

# external manifest of another file with the same name but another extension, or not used: not replaced
cp "${test}/file.c2pa" "${test}/file.ref"
generate tamper "${original}" "${test}/file.bwf"
expect_failure "other" ${sidecar} "${test}/file.bwf"
expect_stderr "other" "it may be the one of another file"
expect_same "other" "${test}/file.ref" "${test}/file.c2pa"
expect_failure "unused" ${sidecar} --remove-chunks=C2PA "${test}/moved.wav"
expect_stderr "unused" "already exists and is not the one of this file"
expect_same "unused" "${test}/moved.ref" "${test}/moved.c2pa"

# files renamed together
cp "${original}" "${test}/before.wav"
expect_success "renamed" ${sidecar} "${test}/before.wav"
mv "${test}/before.wav" "${test}/name.with.dots.wav"
mv "${test}/before.c2pa" "${test}/name.with.dots.c2pa"
expect_success "renamed/history" ${sidecar} "${test}/name.with.dots.wav"
expect_external "renamed/history" "${test}/name.with.dots.wav"

# audio modified, or manifest not readable
cp "${original}" "${test}/issue.wav"
expect_success "issue" ${sidecar} "${test}/issue.wav"
generate tamper "${test}/issue.wav" "${test}/issue.wav"
run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${test}/issue.wav"
check_failure || error "${test}/issue/tampered" "verification succeeded"
expect_status "issue/tampered" "Invalid (external manifest)"
echo "not a manifest" > "${test}/issue.c2pa"
cp "${test}/issue.c2pa" "${test}/issue.ref"
run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${test}/issue.wav"
check_failure || error "${test}/issue/damaged" "verification succeeded"
expect_status "issue/damaged" "Invalid (external manifest)"
expect_failure "issue/damaged/sign" ${sidecar} "${test}/issue.wav"
expect_stderr "issue/damaged/sign" "unable to read the external manifest"
expect_same "issue/damaged/sign" "${test}/issue.ref" "${test}/issue.c2pa"

# signing error, nothing is written
cp "${original}" "${test}/badkey.wav"
expect_failure "badkey" ${sidecar} --C2PA-Sign-Key="${test}/ca.key" --IART="artist" "${test}/badkey.wav"
expect_same "badkey" "${original}" "${test}/badkey.wav"
[ ! -e "${test}/badkey.c2pa" ] || error "${test}/badkey" "external manifest written"

rm -fr "${test}"

exit ${status}
