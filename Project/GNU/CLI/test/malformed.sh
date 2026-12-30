#!/usr/bin/env bash

# Malformed files must be reported as an error, without hang or crash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="malformed"

mkdir "${test}"

fmt='fmt \x10\x00\x00\x00\x01\x00\x02\x00\x80\xbb\x00\x00\x00\xee\x02\x00\x04\x00\x10\x00'

timeout=20

# file, options
run_malformed() {
    local file="${1}"
    shift
    run_bwfmetaedit "${@}" "${file}"
    if [ "${cmd_status}" -ge 128 ] ; then
        error "${test}/$(basename "${file}")" "crash or hang (${cmd_status})"
    fi
}

# data chunk size is 0 but there is silence after it, seen as a huge count of chunks without name
printf 'RIFF\x24\x00\x00\x02WAVE'"${fmt}"'data\x00\x00\x00\x00' > "${test}/silence.wav"
dd if=/dev/zero bs=1048576 count=32 >> "${test}/silence.wav" 2>/dev/null

# No fmt chunk, bext TimeReference can not be converted
(printf 'RIFF\x66\x02\x00\x00WAVEbext\x5a\x02\x00\x00Description'; dd if=/dev/zero bs=591 count=1 2>/dev/null) > "${test}/nofmt.wav"

# bext chunk is too small for the UMID
(printf 'RIFF\x90\x01\x00\x00WAVEbext\x84\x01\x00\x00'; dd if=/dev/zero bs=346 count=1 2>/dev/null; printf '\x01\x00'; dd if=/dev/zero bs=40 count=1 2>/dev/null) > "${test}/smallbext.wav"

# LIST chunk without type
printf 'RIFF\x24\x00\x00\x00WAVE'"${fmt}"'LIST\x00\x00\x00\x00' > "${test}/list.wav"

# Invalid count of channels and bits per sample
printf 'RIFF\x28\x00\x00\x00WAVEfmt \x10\x00\x00\x00\x01\x00\x00\x00\x80\xbb\x00\x00\x00\xee\x02\x00\x04\x00\x00\x00data\x04\x00\x00\x00\x00\x00\x00\x00' > "${test}/fmt.wav"

# RF64 with a chunk outside of the RIFF chunk
printf 'RF64\xff\xff\xff\xffWAVEds64\x1c\x00\x00\x00\x4c\x00\x00\x00\x00\x00\x00\x00\x04\x00\x00\x00\x00\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00'"${fmt}"'data\xff\xff\xff\xff\x00\x00\x00\x00junk\x04\x00\x00\x00\x00\x00\x00\x00' > "${test}/after.wav"

for file in "${test}"/*.wav ; do
    run_malformed "${file}" --out-tech
    run_malformed "${file}" --Description= --Timereference=5
    run_malformed "${file}" --Description=test
done

rm -fr "${test}"

exit ${status}
