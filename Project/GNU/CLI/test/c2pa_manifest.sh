#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="c2pa_manifest"
. ${script_path}/c2pa_helpers.sh

original="${test}/original.wav"
generate make - "${original}"
sign_default="--C2PA-Sign --C2PA-Sign-Certificate=${test}/signer.pem --C2PA-Sign-Key=${test}/signer.key --C2PA-Sign-Algorithm=es256"

# without definition: an existing file is opened, no statement about the origin of its content
for option in "" --IART="other" ; do
    testfile="${test}/default.wav"
    cp "${original}" "${testfile}"
    expect_success "default${option}" ${sign_default} ${option} "${testfile}"
    expect_trusted "default${option}" "${testfile}"
    expect_manifest "default${option}" "${testfile}" <<'EOF'
assert len(m) == 1, len(m)
assert claim(0)["dc:title"] == "default.wav", claim(0)["dc:title"]
assert "digitalSourceType" not in json.dumps(m) and "description" not in json.dumps(m), m
assert actions(0) in (["c2pa.opened"], ["c2pa.opened", "c2pa.edited.metadata"]), actions(0)
assert assertions(0)["c2pa.actions.v2"]["allActionsIncluded"] is True
assert created(0) == ["c2pa.actions.v2", "c2pa.hash.data", "c2pa.ingredient.v3"] and not gathered(0), (created(0), gathered(0))
ingredient = assertions(0)["c2pa.ingredient.v3"]
assert ingredient["relationship"] == "parentOf" and ingredient["dc:title"] == "default.wav" and "activeManifest" not in ingredient, ingredient
EOF
done

# same with a file converted at the same time
testfile="${test}/converted.wav"
generate RF64 "${original}" "${testfile}"
expect_success "converted" --revert-to-riff ${sign_default} --IART="other" "${testfile}"
expect_trusted "converted" "${testfile}"
expect_manifest "converted" "${testfile}" <<'EOF'
assert actions(0) == ["c2pa.opened", "c2pa.repackaged", "c2pa.edited.metadata"], actions(0)
for a in assertions(0)["c2pa.actions.v2"]["actions"][:2]:
    assert [x["url"].split("/")[-1] for x in a["parameters"]["ingredients"]] == ["c2pa.ingredient.v3"], a
EOF

# history: names of the modified fields (not their content) and of the removed chunks, MD5 of the audio data if computed
generate extra "${original}" "${test}/fields.wav"
expect_success "fields" ${sign_default} --IART="artist" --Description="description" --Timereference="1" --remove-chunks=tEsT "${test}/fields.wav"
expect_trusted "fields" "${test}/fields.wav"
expect_manifest "fields" "${test}/fields.wav" <<'EOF'
assert actions(0) == ["c2pa.opened", "c2pa.edited.metadata"], actions(0)
assert parameters(0, 0) == {}, parameters(0, 0)
assert parameters(0, 1) == {"modifiedFields": ["Description", "TimeReference", "IART"], "removedChunks": ["tEsT"], "audioDataModified": False}, parameters(0, 1)
EOF
cp "${original}" "${test}/encoding.wav"
expect_success "encoding" ${sign_default} --write-encoding "${test}/encoding.wav"
expect_manifest "encoding" "${test}/encoding.wav" <<'EOF'
assert parameters(0, 1) == {"modifiedFields": ["Encoding"], "audioDataModified": False}, parameters(0, 1)
EOF
expect_success "encoding/again" ${sign_default} --write-encoding "${test}/encoding.wav"
expect_manifest "encoding/again" "${test}/encoding.wav" <<'EOF'
assert actions(0) == ["c2pa.opened"], actions(0)
EOF
md5="$(python3 -c 'import hashlib; print(hashlib.md5(bytes((i * 7) & 0xFF for i in range(96000))).hexdigest().upper())')"
cp "${original}" "${test}/md5.wav"
expect_success "md5/embed" ${sign_default} --MD5-Embed "${test}/md5.wav"
expect_manifest "md5/embed" "${test}/md5.wav" <<EOF
assert parameters(0, 0) == {"audioDataMD5": "${md5}"}, parameters(0, 0)
assert parameters(0, 1) == {"modifiedFields": ["MD5Stored"], "audioDataModified": False}, parameters(0, 1)
EOF
expect_success "md5/verify" ${sign_default} --MD5-Verify "${test}/md5.wav"
expect_trusted "md5" "${test}/md5.wav"
expect_manifest "md5/verify" "${test}/md5.wav" <<EOF
assert actions(0) == ["c2pa.opened"], actions(0)
assert parameters(0, 0) == {"audioDataMD5": "${md5}", "audioDataMD5Verified": True}, parameters(0, 0)
EOF
generate tamper "${test}/md5.wav" "${test}/md5_tampered.wav"
run_bwfmetaedit --continue-errors ${sign_default} --MD5-Verify "${test}/md5_tampered.wav"
expect_manifest "md5/tampered" "${test}/md5_tampered.wav" <<EOF
assert parameters(0, 0)["audioDataMD5"] != "${md5}" and parameters(0, 0)["audioDataMD5Verified"] is False, parameters(0, 0)
EOF

# declaration by the user, not attributed to the signer except for the origin
cp "${original}" "${test}/described.wav"
expect_success "described" ${sign_default} --IART="artist" --C2PA-Sign-Description='Reason_é_"x"' "${test}/described.wav"
expect_trusted "described" "${test}/described.wav"
expect_manifest "described" "${test}/described.wav" <<'EOF'
assert actions(0) == ["c2pa.opened", "c2pa.edited.metadata"], actions(0)
assert assertions(0)["c2pa.actions.v2"]["allActionsIncluded"] is True
declared = assertions(0)["c2pa.actions.v2__1"]["actions"]
assert declared == [{"action": "c2pa.edited.metadata", "description": 'Reason_é_"x"', "when": assertions(0)["c2pa.actions.v2"]["actions"][1]["when"]}], declared
assert gathered(0) == ["c2pa.actions.v2__1"], gathered(0)
EOF
cp "${original}" "${test}/declared.wav"
expect_success "declared/1" ${sign_default} --C2PA-Sign-Action=c2pa.edited --C2PA-Sign-Source-Type=humanEdits "${test}/declared.wav"
expect_success "declared/2" ${sign_default} --C2PA-Sign-Action=org.example.fixity-check_2 --C2PA-Sign-Description=text "${test}/declared.wav"
expect_trusted "declared" "${test}/declared.wav"
expect_manifest "declared" "${test}/declared.wav" <<'EOF'
declared = [assertions(i)["c2pa.actions.v2__1"]["actions"] for i in range(2)]
assert declared == [
    [{"action": "org.example.fixity-check_2", "description": "text"}],
    [{"action": "c2pa.edited", "digitalSourceType": "http://cv.iptc.org/newscodes/digitalsourcetype/humanEdits"}]], declared
for i in range(2):
    assert actions(i) == ["c2pa.opened"] and gathered(i) == ["c2pa.actions.v2__1"], (actions(i), gathered(i))
    assert assertions(i)["c2pa.actions.v2"]["allActionsIncluded"] is False
EOF
cp "${original}" "${test}/created.wav"
expect_success "created" ${sign_default} --IART="artist" --C2PA-Sign-Action=c2pa.created --C2PA-Sign-Source-Type=digitalCapture "${test}/created.wav"
expect_trusted "created" "${test}/created.wav"
expect_manifest "created" "${test}/created.wav" <<'EOF'
assert actions(0) == ["c2pa.created", "c2pa.edited.metadata"], actions(0)
assert created(0) == ["c2pa.actions.v2", "c2pa.hash.data"] and not gathered(0), (created(0), gathered(0))
EOF
cp "${original}" "${test}/invalid.wav"
for options in Description=text Source-Type=humanEdits Action=c2pa.edited Action=c2pa.created Action=c2pa.opened Action=c2pa.other Action=other Action=org.example. "Action=c2pa.edited --C2PA-Sign-Source-Type=other" ; do
    expect_failure "declaration/${options}" ${sign_default} --C2PA-Sign-${options} "${test}/invalid.wav"
    expect_stderr "declaration/${options}" "C2PA signing, "
    expect_same "declaration/${options}" "${original}" "${test}/invalid.wav"
done

# fields not provided have a default value, no metadata if not requested
cat > "${test}/minimal.json" <<'EOF'
{"assertions":[{"label":"c2pa.actions","data":{"actions":[{"action":"c2pa.created","digitalSourceType":"http://cv.iptc.org/newscodes/digitalsourcetype/humanEdits"}]}}]}
EOF
testfile="${test}/minimal.wav"
cp "${original}" "${testfile}"
expect_success "minimal" ${sign} --C2PA-Sign-Manifest="${test}/minimal.json" --IART="artist" "${testfile}"
expect_trusted "minimal" "${testfile}"
expect_manifest "minimal" "${testfile}" <<'EOF'
assert len(m) == 1, len(m)
assert claim(0)["dc:title"] == "minimal.wav", claim(0)["dc:title"]
assert claim(0)["claim_generator_info"]["name"] == "BWFMetaEdit", claim(0)["claim_generator_info"]
assert claim(0)["claim_generator_info"]["specVersion"] == "2.4.0", claim(0)["claim_generator_info"]
assert actions(0) == ["c2pa.created", "c2pa.edited.metadata"], actions(0)
assert assertions(0)["c2pa.actions.v2"]["allActionsIncluded"] is False
assert created(0) == ["c2pa.actions.v2", "c2pa.hash.data"] and not gathered(0), (created(0), gathered(0))
EOF

# provided fields and assertions are kept, metadata is added to them
cat > "${test}/full.json" <<'EOF'
{"claim_generator_info":[{"name":"Other \"tool\"","version":"1.0"}],"title":"Title é \\","assertions":[{"label":"c2pa.actions","data":{"actions":[{"action":"c2pa.created","digitalSourceType":"http://cv.iptc.org/newscodes/digitalsourcetype/humanEdits"}]}},{"label":"org.example.test","data":{"number":12345678901,"text":"é","list":[1,true,null]}}]}
EOF
testfile="${test}/full.wav"
cp "${original}" "${testfile}"
expect_success "full" ${sign} --C2PA-Sign-Manifest="${test}/full.json" --C2PA-Sign-Metadata \
    --Description="description" --Originator="originator" --OriginatorReference="reference" --OriginationDate="2026-01-02" --OriginationTime="03:04:05" --History='A=PCM,F=48000\B=é"x"' \
    --INAM="name" --IART="artist" --ICOP="copyright" --ICRD="2026-01-02" --IKEY="keyword" --ISRC="source" --ICMT="comment" --IENG="engineer" --IGNR="genre" --ISFT="software" "${testfile}"
expect_trusted "full" "${testfile}"
expect_manifest "full" "${testfile}" <<'EOF'
assert claim(0)["dc:title"] == "Title é \\", claim(0)["dc:title"]
assert claim(0)["claim_generator_info"]["name"] == 'Other "tool"', claim(0)["claim_generator_info"]
assert claim(0)["claim_generator_info"]["specVersion"] == "2.4.0", claim(0)["claim_generator_info"]
assert created(0) == ["c2pa.actions.v2", "c2pa.hash.data"], created(0)
assert gathered(0) == ["cawg.metadata", "org.example.test"], gathered(0)
assert assertions(0)["org.example.test"] == {"number": 12345678901, "text": "é", "list": [1, True, None]}, assertions(0)["org.example.test"]
metadata = {k: v for k, v in assertions(0)["cawg.metadata"].items() if k != "@context"}
assert metadata == {
    "bext:description": "description", "bext:originator": "originator", "bext:originatorReference": "reference",
    "bext:originationDate": "2026-01-02", "bext:originationTime": "03:04:05", "bext:codingHistory": 'A=PCM,F=48000\\B=é"x"',
    "dc:title": "name", "dc:creator": "artist", "dc:rights": "copyright", "dc:date": "2026-01-02", "dc:subject": "keyword", "dc:source": "source",
    "xmpDM:logComment": "comment", "xmpDM:engineer": "engineer", "xmpDM:genre": "genre", "xmp:CreatorTool": "software"}, metadata
prefixes = {k.split(":")[0] for k in metadata}
assert prefixes <= set(assertions(0)["cawg.metadata"]["@context"]), prefixes
EOF

# history: one more manifest per signature, metadata edition is declared only if there is one
testfile="${test}/history.wav"
cp "${original}" "${testfile}"
expect_success "history/1" ${sign} "${testfile}"
expect_success "history/2" ${sign_default} --IART="other" "${testfile}"
expect_success "history/3" ${sign_default} "${testfile}"
expect_trusted "history" "${testfile}"
expect_manifest "history" "${testfile}" <<'EOF'
assert len(m) == 3, len(m)
found = sorted(actions(i) for i in range(3))
assert found == [["c2pa.created"], ["c2pa.opened"], ["c2pa.opened", "c2pa.edited.metadata"]], found
assert actions(0) == ["c2pa.opened"], actions(0)
ingredient = [v for k, v in assertions(0).items() if k.startswith("c2pa.ingredient")]
assert len(ingredient) == 1 and ingredient[0]["relationship"] == "parentOf", ingredient
for i in range(3):
    assert claim(i)["claim_generator_info"]["specVersion"] == "2.4.0", claim(i)["claim_generator_info"]
    assert not gathered(i), gathered(i)
    a = assertions(i)["c2pa.actions.v2"]
    if a["actions"][0]["action"] == "c2pa.opened":
        assert a["allActionsIncluded"] is True
        assert created(i) == ["c2pa.actions.v2", "c2pa.hash.data", "c2pa.ingredient.v3"], created(i)
        assert [x["url"].split("/")[-1] for x in a["actions"][0]["parameters"]["ingredients"]] == ["c2pa.ingredient.v3"], a
        for x in a["actions"]:
            assert x["softwareAgent"]["name"] == "BWFMetaEdit" and x["when"].endswith("Z"), x
EOF

# what is declared by the user is not attributed to the signer
echo '{"assertions":[{"label":"c2pa.actions","data":{"actions":[{"action":"c2pa.edited.metadata","description":"by the user"}]}}]}' > "${test}/edited.json"
testfile="${test}/edited.wav"
cp "${original}" "${testfile}"
expect_success "edited/1" ${sign} "${testfile}"
expect_success "edited/2" ${sign} --C2PA-Sign-Manifest="${test}/edited.json" --IART="other" "${testfile}"
expect_trusted "edited" "${testfile}"
expect_manifest "edited" "${testfile}" <<'EOF'
assert actions(0) == ["c2pa.opened", "c2pa.edited.metadata"], actions(0)
assert actions(0, "c2pa.actions.v2__1") == ["c2pa.edited.metadata"], assertions(0)
assert assertions(0)["c2pa.actions.v2__1"]["actions"][0]["description"] == "by the user"
assert assertions(0)["c2pa.actions.v2"]["allActionsIncluded"] is False
assert gathered(0) == ["c2pa.actions.v2__1"], gathered(0)
EOF

# except if the user asks for it
echo '{"assertions":[{"label":"c2pa.actions","created":true,"data":{"actions":[{"action":"c2pa.edited.metadata","description":"by the user"}]}}]}' > "${test}/attributed.json"
testfile="${test}/attributed.wav"
cp "${original}" "${testfile}"
expect_success "attributed/1" ${sign} "${testfile}"
expect_success "attributed/2" ${sign} --C2PA-Sign-Manifest="${test}/attributed.json" --IART="other" "${testfile}"
expect_trusted "attributed" "${testfile}"
expect_manifest "attributed" "${testfile}" <<'EOF'
assert created(0) == ["c2pa.actions.v2", "c2pa.actions.v2__1", "c2pa.hash.data", "c2pa.ingredient.v3"] and not gathered(0), (created(0), gathered(0))
EOF

# origin declared again: no history, with a warning
testfile="${test}/origin.wav"
cp "${original}" "${testfile}"
expect_success "origin/1" ${sign} "${testfile}"
expect_success "origin/2" -v ${sign} "${testfile}"
expect_stderr "origin/2" "history of the existing manifest is not kept"
expect_trusted "origin" "${testfile}"
expect_manifest "origin" "${testfile}" <<'EOF'
assert len(m) == 1, len(m)
EOF

# audio modified after the first signature: the second signature is valid, the issue stays visible in the history
testfile="${test}/tampered.wav"
cp "${original}" "${test}/tampered1.wav"
expect_success "tampered/1" ${sign} "${test}/tampered1.wav"
generate tamper "${test}/tampered1.wav" "${testfile}"
expect_success "tampered/2" ${sign_default} "${testfile}"
expect_trusted "tampered" "${testfile}"
expect_manifest "tampered" "${testfile}" <<'EOF'
assert len(m) == 2, len(m)
ingredient = json.dumps([v for k, v in assertions(0).items() if k.startswith("c2pa.ingredient")])
assert "assertion.dataHash.mismatch" in ingredient, ingredient
EOF

# signed manifest modified
testfile="${test}/title.wav"
cp "${original}" "${testfile}"
expect_success "title" ${sign} "${testfile}"
python3 -c 'import sys; b = open(sys.argv[1], "rb").read(); assert b.count(b"C2PA_test") == 1; open(sys.argv[1], "wb").write(b.replace(b"C2PA_test", b"C2PA_Test"))' "${testfile}" || error "${test}/title" "title not found"
expect_failure "title/verify" --C2PA-Verify ${anchors} --out-tech "${testfile}"
expect_status "title/verify" "Invalid"

rm -fr "${test}"

exit ${status}
