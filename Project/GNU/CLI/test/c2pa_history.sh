#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="c2pa_history"

. ${script_path}/c2pa_helpers.sh

sign_default="--C2PA-Sign --C2PA-Sign-Certificate=${test}/signer.pem --C2PA-Sign-Key=${test}/signer.key --C2PA-Sign-Algorithm=es256"
original="${test}/original.wav"
generate make - "${original}"

# Content of the report, checked by the Python code in stdin: "h" is the list of lines
expect_history() {
    cat > "${test}/check.py" <<'EOF'
import csv, sys
h = list(csv.DictReader(open(sys.argv[1], encoding='utf-8', newline=''), strict=True))
assert not [i for i in h if None in i or None in i.values()], "invalid count of columns"
def column(name): return [i[name] for i in h]
EOF
    cat >> "${test}/check.py"
    local message
    message="$(python3 "${test}/check.py" "${2}" 2>&1)" || error "${test}/${1}" "unexpected report: ${message}: $(cat "${2}")"
}

# no manifest
expect_success "none" --out-C2PA-history="${test}/none.csv" "${original}"
expect_history "none" "${test}/none.csv" <<'EOF'
assert len(h) == 1
assert {k: v for k, v in h[0].items() if v} == {"FileName": h[0]["FileName"], "Status": "No"}, h
EOF

# several files, with their new signature
cp "${original}" "${test}/one.wav"
cp "${original}" "${test}/two.wav"
expect_success "sign" ${sign_default} ${anchors} --IARL=archive --IART=artist --MD5-Embed --C2PA-Sign-Description='a,"b"' --out-C2PA-history="${test}/sign.csv" "${test}/one.wav" "${test}/two.wav"
expect_history "sign" "${test}/sign.csv" <<'EOF'
assert [i.split("/")[-1] for i in column("FileName")] == ["one.wav"] * 3 + ["two.wav"] * 3
assert column("Title") == ["one.wav"] * 3 + ["two.wav"] * 3
assert column("Manifest") == ["1"] * 6
assert column("Action") == ["c2pa.opened", "c2pa.edited.metadata", "c2pa.edited.metadata"] * 2
assert column("AttributedToSigner") == ["Yes", "Yes", "No"] * 2
assert column("Description") == ["", "", 'a,"b"'] * 2
assert [i.split(" ")[0] for i in column("Software")] == ["BWFMetaEdit", "BWFMetaEdit", ""] * 2
assert h[0]["Ingredient"] == "one.wav (parentOf)"
assert h[0]["Details"].startswith("audioDataMD5: ") and len(h[0]["Details"]) == 46
assert h[1]["Details"] == "audioDataModified: false; modifiedFields: MD5Stored, IARL, IART"
assert column("Status") == ["Trusted"] * 6
assert column("Signer") == ["Signer (BWF MetaEdit tests)"] * 6
assert len(set(column("ManifestID"))) == 2
assert all(len(i) == 20 and i.endswith("Z") for i in column("Date"))
EOF

# file modified without signing it, then signed again: the oldest manifest is first, with its status when it was replaced
generate tamper "${test}/one.wav" "${test}/changed.wav"
expect_success "changed/sign" ${sign_default} --C2PA-Sign-Action=c2pa.enhanced --C2PA-Sign-Source-Type=algorithmicallyEnhanced "${test}/changed.wav"
expect_success "changed" ${anchors} --out-C2PA-history="${test}/changed.csv" "${test}/changed.wav"
expect_history "changed" "${test}/changed.csv" <<'EOF'
assert column("Manifest") == ["1", "1", "1", "2", "2"]
assert column("Title") == ["one.wav"] * 3 + ["changed.wav"] * 2
assert column("Action")[3:] == ["c2pa.opened", "c2pa.enhanced"]
assert column("SourceType") == [""] * 4 + ["algorithmicallyEnhanced"]
assert column("AttributedToSigner")[3:] == ["Yes", "No"]
assert column("Status") == ["Invalid (content modified after the signature)"] * 3 + ["Trusted"] * 2
EOF
expect_success "untrusted" --out-C2PA-history="${test}/untrusted.csv" "${test}/changed.wav"
expect_history "untrusted" "${test}/untrusted.csv" <<'EOF'
assert column("Status") == ["Invalid (content modified after the signature)"] * 3 + ["Valid (signer not trusted)"] * 2
EOF

# same content if displayed
expect_success "display" ${anchors} --out-C2PA-history "${test}/changed.wav"
[ "${cmd_stdout}" == "$(cat "${test}/changed.csv")" ] || error "${test}/display" "display is different: ${cmd_stdout}"
expect_success "display/file" ${anchors} --out-C2PA-history=- "${test}/changed.wav"
[ "${cmd_stdout}" == "$(cat "${test}/changed.csv")" ] || error "${test}/display/file" "display is different: ${cmd_stdout}"
expect_failure "display/several" --out-C2PA-history --out-tech "${test}/changed.wav"

# external manifest
cp "${original}" "${test}/external.wav"
expect_success "external" ${sign_default} ${anchors} --C2PA-Sign-Sidecar --out-C2PA-history="${test}/external.csv" "${test}/external.wav"
expect_history "external" "${test}/external.csv" <<'EOF'
assert column("Action") == ["c2pa.opened"]
assert column("Status") == ["Trusted"]
EOF

# external manifest with 3 signatures, then modified. The list of manifests is not signed, so anybody can add one
cat > "${test}/store.py" <<'EOF'
import struct, sys

def read(name): # description of the store, then the manifests, the oldest first
    b = open(name, 'rb').read()[8:]
    boxes = []
    while b:
        size = struct.unpack('>I', b[:4])[0]
        boxes.append(b[:size])
        b = b[size:]
    return boxes

def renamed(manifest):
    pos = manifest.index(b'urn:c2pa:') + 9
    return manifest.replace(manifest[pos:pos+36], b'00000000-0000-4000-8000-000000000001')

command, dest, source = sys.argv[1:4]
boxes = read(source)
if command == 'modify': # content of the first manifest
    boxes[1] = boxes[1].replace(b'step1', b'fake1')
elif command == 'add': # copy of the first manifest with another content, not used by another manifest
    boxes.insert(1, renamed(boxes[1]).replace(b'step1', b'fake1'))
else: # last manifest of another store, not used by another manifest
    boxes.insert(1, renamed(read(sys.argv[4])[-1]))
b = b''.join(boxes)
open(dest, 'wb').write(struct.pack('>I', len(b) + 8) + b'jumb' + b)
EOF
testfile="${test}/steps.wav"
cp "${original}" "${testfile}"
sign_step="${sign_default} --C2PA-Sign-Sidecar --C2PA-Sign-Action=c2pa.enhanced"
for i in 1 2 3 ; do
    expect_success "steps/${i}" ${sign_step} ${anchors} --C2PA-Sign-Description=step${i} "${testfile}"
done

# Arguments: name of the check, Python code about the history
check_steps() {
    cp "${testfile}" "${test}/${1}.wav"
    expect_success "${1}/history" ${anchors} --out-C2PA-history="${test}/${1}.csv" "${test}/${1}.wav"
    expect_history "${1}/history" "${test}/${1}.csv" <<EOF
steps = [i for i in h if i["Action"] == "c2pa.enhanced"]
assert len(h) == 2 * len(steps)
assert [i["Manifest"] for i in steps] == [str(i + 1) for i in range(len(steps))]
def step(name): return [i[name] for i in steps]
${2}
EOF
}
cp "${test}/steps.c2pa" "${test}/steps_valid.c2pa"
check_steps "steps_valid" '
assert step("Description") == ["step1", "step2", "step3"]
assert step("Status") == ["Trusted"] * 3'

python3 "${test}/store.py" add "${test}/steps_added.c2pa" "${test}/steps.c2pa"
check_steps "steps_added" '
assert step("Description") == ["step1", "step2", "step3"]
assert step("Status") == ["Trusted"] * 3'

modified='
assert step("Description")[:3] == ["fake1", "step2", "step3"]
assert step("Status") == ["Invalid"] + ["Trusted"] * (len(steps) - 1)'
python3 "${test}/store.py" modify "${test}/steps_modified.c2pa" "${test}/steps.c2pa"
check_steps "steps_modified" "${modified}"

# the issue is known by the next signer
cp "${testfile}" "${test}/steps_known.wav"
cp "${test}/steps_modified.c2pa" "${test}/steps_known.c2pa"
expect_success "steps_known/sign" ${sign_step} ${anchors} --C2PA-Sign-Description=step4 "${test}/steps_known.wav"
check_steps "steps_known" "${modified}
assert len(steps) == 4"

# the issue is only in a manifest which is not used
python3 "${test}/store.py" insert "${test}/steps_other.c2pa" "${test}/steps_modified.c2pa" "${test}/steps_known.c2pa"
check_steps "steps_other" "${modified}
assert len(steps) == 3"

# manifest not readable
generate damage "${test}/two.wav" "${test}/damaged.wav"
expect_failure "damaged" --C2PA-Verify --continue-errors --out-C2PA-history="${test}/damaged.csv" "${test}/damaged.wav"
expect_history "damaged" "${test}/damaged.csv" <<'EOF'
assert column("Status") == ["Invalid"]
assert column("Action") == [""]
EOF

rm -fr "${test}"

exit ${status}
