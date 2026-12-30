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
assert claim(0)["dc:title"] == "default", claim(0)["dc:title"]
assert "digitalSourceType" not in json.dumps(m), m
assert actions(0) in (["c2pa.opened"], ["c2pa.opened", "c2pa.edited.metadata"]), actions(0)
assert assertions(0)["c2pa.actions.v2"]["allActionsIncluded"] is True
assert created(0) == ["c2pa.actions.v2", "c2pa.hash.data", "c2pa.ingredient.v3"] and not gathered(0), (created(0), gathered(0))
ingredient = assertions(0)["c2pa.ingredient.v3"]
assert ingredient["relationship"] == "parentOf" and ingredient["dc:title"] == "default" and "activeManifest" not in ingredient, ingredient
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
assert claim(0)["dc:title"] == "minimal", claim(0)["dc:title"]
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

# the edition already declared by the user is not declared twice, and what is declared by the user is not attributed to the signer
echo '{"assertions":[{"label":"c2pa.actions","data":{"actions":[{"action":"c2pa.edited.metadata","description":"by the user"}]}}]}' > "${test}/edited.json"
testfile="${test}/edited.wav"
cp "${original}" "${testfile}"
expect_success "edited/1" ${sign} "${testfile}"
expect_success "edited/2" ${sign} --C2PA-Sign-Manifest="${test}/edited.json" --IART="other" "${testfile}"
expect_trusted "edited" "${testfile}"
expect_manifest "edited" "${testfile}" <<'EOF'
assert actions(0) == ["c2pa.opened"], actions(0)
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
