#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="truncated"
testfile="test.wav"

mkdir "${test}"

ffmpeg -nostdin -f lavfi -i anoisesrc=duration=2 ${test}/${testfile} >/dev/null 2>&1 || fatal "internal" "ffmpeg command failed"
truncate -s 100000 "${test}/${testfile}" || fatal "internal" "truncate command failed"
cp "${test}/${testfile}" "${test}/${testfile}.ref"

# Truncated files are not modified by default
run_bwfmetaedit --IART="iart_string" "${test}/${testfile}"
if [ "${?}" -eq 0 ] ; then
    error "${test}/default" "command succeeded"
fi
if ! grep -q "changes are not saved" <<< "${cmd_stderr}" ; then
    error "${test}/default" "no message about changes not saved"
fi
if ! cmp -s "${test}/${testfile}" "${test}/${testfile}.ref" ; then
    error "${test}/default" "truncated file was modified"
fi

# Truncated files are corrected on demand
run_bwfmetaedit --accept-truncated --IART="iart_string" "${test}/${testfile}"
check_success
if [ "${?}" -ne 0 ] ; then
    error "${test}/accept" "command failed"
fi

run_bwfmetaedit --out-core "${test}/${testfile}"
check_success
if [ "${?}" -ne 0 ] ; then
    error "${test}/accept" "file is still invalid"
fi
if ! grep -q "iart_string" <<< "${cmd_stdout}" ; then
    error "${test}/accept" "metadata was not saved"
fi
if ! cmp -s <(ffmpeg -nostdin -v quiet -i "${test}/${testfile}" -f s16le -) <(ffmpeg -nostdin -v quiet -i "${test}/${testfile}.ref" -f s16le -) ; then
    error "${test}/accept" "audio data was modified"
fi

rm -fr "${test}"

exit ${status}
