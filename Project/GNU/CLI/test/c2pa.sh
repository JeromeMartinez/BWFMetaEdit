#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="c2pa"

. ${script_path}/c2pa_helpers.sh

signed="${test}/signed.wav"

# not signed
generate make - "${test}/original.wav"
run_bwfmetaedit --C2PA-Verify "${test}/original.wav"
check_failure || error "${test}/unsigned" "verification of a file without C2PA chunk succeeded"

# sign, with a metadata change at the same time
cp "${test}/original.wav" "${signed}"
run_bwfmetaedit ${sign} --IART="artist" "${signed}"
check_success || error "${test}/sign" "command failed"
[ ! -e "${signed}.c2pasign.tmp" ] || error "${test}/sign" "temporary file not removed"
run_bwfmetaedit --out-core "${signed}"
contains "artist" "${cmd_stdout}" || error "${test}/sign" "metadata not written"

# not verified, trusted, not trusted
run_bwfmetaedit --out-tech "${signed}"
expect_status "status" "Yes"
run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${signed}"
check_success || error "${test}/trusted" "verification failed"
expect_status "trusted" "Trusted"
run_bwfmetaedit --C2PA-Verify --out-tech "${signed}"
check_failure || error "${test}/untrusted" "verification succeeded with an unknown signer"
expect_status "untrusted" "Valid (signer not trusted)"
contains "signingCredential.untrusted" "${cmd_stderr}" || error "${test}/untrusted" "reason not displayed"

# trust anchors not readable as certificates
run_bwfmetaedit --C2PA-Verify --C2PA-User-Anchors="${test}/manifest.json" "${signed}"
check_failure || error "${test}/anchors" "invalid trust anchors are ignored"
contains "Unable to read certificates in PEM format" "${cmd_stderr}" || error "${test}/anchors" "reason not displayed"

# crJSON output
run_bwfmetaedit --out-C2PA-json "${signed}"
check_success || error "${test}/out-c2pa-json" "command failed"
python3 -c 'import json, sys; m = json.load(open(sys.argv[1]))["manifests"]; sys.exit(len(m) != 1 or "C2PA_test" not in json.dumps(m))' "${signed}.C2PA.json" || error "${test}/out-c2pa-json" "output is missing/invalid"

# audio modified after signing
generate tamper "${signed}" "${test}/tampered.wav"
run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${test}/tampered.wav"
check_failure || error "${test}/tampered" "verification succeeded"
expect_status "tampered" "Invalid"
contains "assertion.dataHash.mismatch" "${cmd_stderr}" || error "${test}/tampered" "reason not displayed"

# manifest not readable
generate damage "${signed}" "${test}/damaged.wav"
run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${test}/damaged.wav"
check_failure || error "${test}/damaged" "verification succeeded"
expect_status "damaged" "Invalid"
contains "unable to read the manifest" "${cmd_stderr}" || error "${test}/damaged" "reason not displayed"

# RF64 and BW64, not supported by the C2PA library
for format in RF64 BW64 ; do
    testfile="${test}/${format}.wav"
    generate ${format} "${signed}" "${testfile}"
    run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${testfile}"
    check_failure || error "${test}/${format}/verify" "verification succeeded"
    expect_status "${format}/verify" "Yes"
    contains "not supported by the C2PA library" "${cmd_stderr}" || error "${test}/${format}/verify" "reason not displayed"
    run_bwfmetaedit ${sign} "${testfile}"
    check_failure || error "${test}/${format}/sign" "signing succeeded"
    contains "not supported by the C2PA library" "${cmd_stderr}" || error "${test}/${format}/sign" "reason not displayed"
done

# --reject-c2pa
cp "${signed}" "${test}/reject.wav"
run_bwfmetaedit --reject-c2pa --IART="other" "${test}/reject.wav"
check_failure || error "${test}/reject" "modification accepted"
cmp -s "${signed}" "${test}/reject.wav" || error "${test}/reject" "file modified"

# modification without signing again, then signing again
run_bwfmetaedit -v --IART="other" "${test}/reject.wav"
contains "the existing manifest is no longer valid" "${cmd_stderr}" || error "${test}/modified" "no warning about the signature: ${cmd_stderr}"
run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${test}/reject.wav"
expect_status "modified" "Invalid"
run_bwfmetaedit ${sign} "${test}/reject.wav"
run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${test}/reject.wav"
expect_status "signed-again" "Trusted"

# signing again without origin, the previous manifest is kept as history. Metadata in the manifest
echo '{"title":"C2PA_edit"}' > "${test}/edit.json"
history_sign="${sign} --C2PA-Sign-Manifest=${test}/edit.json --C2PA-Sign-Metadata"
cp "${signed}" "${test}/history.wav"
run_bwfmetaedit ${history_sign} --IART='é"quoted"' "${test}/history.wav"
check_success || error "${test}/history" "signing failed"
run_bwfmetaedit --C2PA-Verify ${anchors} --out-tech "${test}/history.wav"
expect_status "history" "Trusted"
run_bwfmetaedit --out-C2PA-json "${test}/history.wav"
python3 - "${test}/history.wav.C2PA.json" <<'EOF' || error "${test}/history" "unexpected manifest content"
import json, sys
m = json.load(open(sys.argv[1], encoding='utf-8'))["manifests"]
assert len(m) == 2
actions = [a["action"] for a in m[0]["assertions"]["c2pa.actions.v2"]["actions"]]
assert actions == ["c2pa.opened", "c2pa.edited.metadata"], actions
assert m[0]["assertions"]["cawg.metadata"]["dc:creator"] == 'é"quoted"'
assert "C2PA_test" in json.dumps(m[1])
EOF

# existing manifest not readable, history can not be kept and the file must not be changed
cp "${test}/damaged.wav" "${test}/damaged2.wav"
run_bwfmetaedit ${history_sign} --IART="other" "${test}/damaged2.wav"
check_failure || error "${test}/history/damaged" "signing succeeded"
cmp -s "${test}/damaged.wav" "${test}/damaged2.wav" || error "${test}/history/damaged" "file modified"

# trust list replacing the built-in one
run_bwfmetaedit --C2PA-Verify --C2PA-Trust-List="${test}/ca.pem" --out-tech "${signed}"
expect_status "trust-list" "Trusted"
run_bwfmetaedit --C2PA-Trust-List="${test}/missing.pem" "${signed}"
check_failure || error "${test}/trust-list" "missing file accepted"

# signing error, the file must not be changed
cp "${test}/original.wav" "${test}/badkey.wav"
for key in ca.pem ca.key ; do # not a key, key of another certificate
    run_bwfmetaedit ${sign} --C2PA-Sign-Key="${test}/${key}" --IART="other" "${test}/badkey.wav"
    check_failure || error "${test}/badkey/${key}" "signing succeeded"
    cmp -s "${test}/original.wav" "${test}/badkey.wav" || error "${test}/badkey/${key}" "file modified"
done
[ ! -e "${test}/badkey.wav.c2pasign.tmp" ] || error "${test}/badkey" "temporary file not removed"

rm -fr "${test}"

exit ${status}
