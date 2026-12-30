#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="split"

mkdir "${test}"

# file, output is raw audio
samples() {
    ffmpeg -nostdin -i "${1}" -f s16le - 2>/dev/null
}

ffmpeg -nostdin -f lavfi -i anoisesrc=duration=2:sample_rate=48000 -ac 2 -c:a pcm_s16le "${test}/test.wav" >/dev/null 2>&1 || fatal "internal" "ffmpeg command failed"

cat > "${test}/cue.xml" <<EOF
<Cues>
<Cue><ID>1</ID><Position>10000</Position><DataChunkID>0x64617461</DataChunkID><ChunkStart>0</ChunkStart><BlockStart>0</BlockStart><SampleOffset>10000</SampleOffset><Label>first</Label></Cue>
<Cue><ID>2</ID><Position>50001</Position><DataChunkID>0x64617461</DataChunkID><ChunkStart>0</ChunkStart><BlockStart>0</BlockStart><SampleOffset>50001</SampleOffset><Label>second</Label></Cue>
</Cues>
EOF

run_bwfmetaedit --split=cue "${test}/test.wav"
check_failure
if [ "${?}" -ne 0 ] ; then
    error "${test}/nocue" "command succeeded without cue point"
fi

run_bwfmetaedit --Description="split" --TimeReference=1000 --in-cue="${test}/cue.xml" "${test}/test.wav"
cp "${test}/test.wav" "${test}/original.wav"

run_bwfmetaedit --split=cue "${test}/test.wav"
check_success
if [ "${?}" -ne 0 ] ; then
    error "${test}/cue" "command failed"
fi

contains "test.002.wav: from sample 10000, first" "${cmd_stdout}" || error "${test}/cue" "wrong output"
cmp -s "${test}/test.wav" "${test}/original.wav" || error "${test}/cue" "input file is modified"
[ "$(cat <(samples "${test}/test.001.wav") <(samples "${test}/test.002.wav") <(samples "${test}/test.003.wav") | md5sum)" == "$(samples "${test}/test.wav" | md5sum)" ] || error "${test}/cue" "audio is different"
[ "$(samples "${test}/test.002.wav" | wc -c)" -eq "$((40001*4))" ] || error "${test}/cue" "wrong duration"

run_bwfmetaedit --out-core "${test}/test.003.wav"
contains ",split,.*,51001," "${cmd_stdout}" || error "${test}/cue" "wrong metadata"

run_bwfmetaedit --split=cue "${test}/test.wav"
check_failure
if [ "${?}" -ne 0 ] ; then
    error "${test}/overwrite" "existing files are overwritten"
fi

# several fmt and data chunks, with different sampling rates
rm "${test}"/test.*
for rate in 48000 96000 ; do
    ffmpeg -nostdin -f lavfi -i anoisesrc=duration=1:sample_rate=${rate} -c:a pcm_s16le -fflags +bitexact "${test}/${rate}.wav" >/dev/null 2>&1 || fatal "internal" "ffmpeg command failed"
done
run_bwfmetaedit --TimeReference=480 "${test}/48000.wav"
cat "${test}/48000.wav" "${test}/96000.wav" > "${test}/test.wav"

run_bwfmetaedit --split=fmt "${test}/test.wav"
check_success
if [ "${?}" -ne 0 ] ; then
    error "${test}/fmt" "command failed"
fi

for file in "48000.wav test.001.wav" "96000.wav test.002.wav" ; do
    set -- ${file}
    [ "$(samples "${test}/${1}" | md5sum)" == "$(samples "${test}/${2}" | md5sum)" ] || error "${test}/fmt" "audio is different"
done

run_bwfmetaedit --out-core "${test}/test.002.wav"
contains ",96960," "${cmd_stdout}" || error "${test}/fmt" "wrong TimeReference"
run_bwfmetaedit --out-tech "${test}/test.002.wav"
contains ",96000," "${cmd_stdout}" || error "${test}/fmt" "wrong sampling rate"

rm -fr "${test}"

exit ${status}
