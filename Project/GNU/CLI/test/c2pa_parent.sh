#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="c2pa_parent"

. ${script_path}/c2pa_helpers.sh

credentials="--C2PA-Sign-Certificate=${test}/signer.pem --C2PA-Sign-Key=${test}/signer.key --C2PA-Sign-Algorithm=es256"
sign_default="--C2PA-Sign ${credentials}"
master="${test}/master.wav"
copy="${test}/copy.wav"
sign_parent="${sign_default} --C2PA-Sign-Parent=${master} --C2PA-Sign-Action=c2pa.transcoded"
generate make - "${test}/make.wav"
generate tamper "${test}/make.wav" "${test}/copy.ref" # other audio data
generate extra "${test}/make.wav" "${test}/master.ref" # other chunk
cmp -s "${test}/copy.ref" "${test}/master.ref" && fatal "internal" "files are same"

# parent file without manifest
cp "${test}/master.ref" "${master}"
cp "${test}/copy.ref" "${copy}"
expect_success "unsigned" ${sign_parent} --C2PA-Sign-Description=access-copy "${copy}"
expect_trusted "unsigned" "${copy}"
expect_same "unsigned" "${test}/master.ref" "${master}"
expect_manifest "unsigned" "${copy}" <<'EOF'
assert len(m) == 1
assert actions(0) == ["c2pa.opened"] and actions(0, "c2pa.actions.v2__1") == ["c2pa.transcoded"], assertions(0)
assert assertions(0)["c2pa.actions.v2"]["allActionsIncluded"] == False, assertions(0)
ingredient = assertions(0)["c2pa.ingredient.v3"]
assert ingredient["dc:title"] == "master.wav" and ingredient["relationship"] == "parentOf" and "activeManifest" not in ingredient, ingredient
assert claim(0)["dc:title"] == "copy.wav", claim(0)
EOF

# parent file with a manifest, kept as history, in the parent file or in an external file, parent file as RIFF or RF64
for format in RIFF RIFF-external RF64-external ; do
    rm -f "${test}/master.c2pa"
    if [ "${format#RF64}" != "${format}" ] ; then
        generate RF64 "${test}/master.ref" "${master}"
    else
        cp "${test}/master.ref" "${master}"
    fi
    option=
    [ "${format%-external}" != "${format}" ] && option=--C2PA-Sign-Sidecar
    expect_success "${format}/master" ${sign_default} ${option} --C2PA-Sign-Action=org.example.digitized "${master}"
    cp "${master}" "${test}/master.signed"
    for modification in "" --IART=artist ; do
        cp "${test}/copy.ref" "${copy}"
        expect_success "${format}${modification}" ${sign_parent} --MD5-Embed ${modification} "${copy}"
        expect_trusted "${format}${modification}" "${copy}"
        expect_same "${format}${modification}" "${test}/master.signed" "${master}"
        expect_manifest "${format}${modification}" "${copy}" <<EOF
assert len(m) == 2
assert actions(0) == ["c2pa.opened", "c2pa.edited.metadata"], assertions(0)
assert parameters(0, 0) == {}, parameters(0, 0) # the MD5 is not the one of the parent file
assert len(parameters(0, 1)["audioDataMD5"]) == 32, parameters(0, 1)
ingredient = assertions(0)["c2pa.ingredient.v3"]
assert ingredient["dc:title"] == "master.wav" and "activeManifest" in ingredient, ingredient
results = ingredient["validationResults"]["activeManifest"]
assert "assertion.dataHash.match" in [r["code"] for r in results["success"]], results
assert claim(1)["dc:title"] == "master.wav" and actions(1, "c2pa.actions.v2__1") == ["org.example.digitized"], m[1]
EOF
    done
done
run_bwfmetaedit ${anchors} --out-C2PA-history "${copy}"
[ "$(printf '%s\n' "${cmd_stdout}" | cut -d, -f2,3,4 | tr '\n' ' ')" = "Manifest,Title,Action 1,master.wav,c2pa.opened 1,master.wav,org.example.digitized 2,copy.wav,c2pa.opened 2,copy.wav,c2pa.edited.metadata 2,copy.wav,c2pa.transcoded " ] || error "${test}/history" "unexpected history: ${cmd_stdout}"

# the signed file already has a manifest, it is replaced
expect_success "replaced" -v ${sign_parent} "${copy}"
expect_stderr "replaced" "the history of the existing manifest is not kept"
expect_trusted "replaced" "${copy}"
expect_manifest "replaced" "${copy}" <<'EOF'
assert len(m) == 2 and claim(1)["dc:title"] == "master.wav", m
EOF

# external manifest for the signed file
cp "${test}/copy.ref" "${copy}"
expect_success "external" ${sign_parent} --C2PA-Sign-Sidecar "${copy}"
expect_same "external" "${test}/copy.ref" "${copy}"
expect_success "external/verify" --C2PA-Verify ${anchors} --out-tech "${copy}"
expect_status "external/verify" "Trusted (external manifest)"
expect_manifest "external" "${copy}" <<'EOF'
assert len(m) == 2 and claim(1)["dc:title"] == "master.wav", m
EOF
rm -f "${test}/copy.c2pa"

# not possible, the file is not modified
echo '{"assertions":[{"label":"c2pa.actions.v2","data":{"actions":[{"action":"c2pa.created","digitalSourceType":"http://cv.iptc.org/newscodes/digitalsourcetype/digitalCapture"}]}}]}' > "${test}/created.json"
cp "${test}/master.c2pa" "${test}/other.c2pa"
cp "${test}/copy.ref" "${test}/other.wav"
expect_invalid() { # name, message, options
    local name="${1}" ; local message="${2}" ; shift 2
    cp "${test}/copy.ref" "${copy}"
    expect_failure "${name}" ${sign_default} --IART=artist "$@" "${copy}"
    expect_stderr "${name}" "${message}"
    expect_same "${name}" "${test}/copy.ref" "${copy}"
}
expect_invalid "no-action" "there is a parent file without declared action" --C2PA-Sign-Parent="${master}"
expect_invalid "absent" "absent.wav is not a readable WAV file" --C2PA-Sign-Parent="${test}/absent.wav"
expect_invalid "not-wav" "manifest.json is not a readable WAV file" --C2PA-Sign-Parent="${test}/manifest.json"
expect_invalid "twice" "the origin of the content is stated twice" --C2PA-Sign-Parent="${master}" --C2PA-Sign-Manifest="${test}/created.json"
expect_invalid "twice/action" "the origin of the content is stated twice" --C2PA-Sign-Parent="${master}" --C2PA-Sign-Action=c2pa.created --C2PA-Sign-Source-Type=digitalCapture
expect_invalid "other-manifest" "does not match the file" --C2PA-Sign-Action=c2pa.transcoded --C2PA-Sign-Parent="${test}/other.wav"

rm -fr "${test}"

exit ${status}
