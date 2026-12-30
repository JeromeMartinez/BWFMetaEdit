#!/usr/bin/env bash

# TODO: make bwfmetaedit returns error ?

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="null"
testfile="test.wav"

mkdir "${test}"

ffmpeg -nostdin -f lavfi -i anoisesrc=duration=2 ${test}/${testfile} >/dev/null 2>&1 || fatal "internal" "ffmpeg command failed"

run_bwfmetaedit --Description="description_string" "${test}/${testfile}"
check_success
if [ "${?}" -ne 0 ] ; then
    error "${test}/add" "command failed"
fi

run_bwfmetaedit --IART="iart_string" "${test}/${testfile}"
check_success
if [ "${?}" -ne 0 ] ; then
    error "${test}/add" "command failed"
fi

if [ "$(xxd -p -l 1 -s 62 ${test}/${testfile})" -ne "0" ] ; then
    error "${test}/add" "not null terminated description string"
fi

if [ "$(xxd -p -l 1 -s 955 ${test}/${testfile})" -ne "0" ] ; then
    error "${test}/add" "not null terminated iart string"
fi

# padding byte not null, sample from https://github.com/MediaArea/BWFMetaEdit/issues/155
echo "524946466A00000057415645666D742028000000FEFF010044AC0000CC04020003001800160018000400000001000000000010008000" \
     "00AA00389B71646174610B0000000000000000000000000000514C4953541A000000494E464F49434D540E00000050616464696E6720" \
     "427974652E00" | xxd -r -p > "${test}/padding.wav"

run_bwfmetaedit --out-core "${test}/padding.wav"
if ! contains "Padding Byte." "${cmd_stdout}" ; then
    error "${test}/padding" "chunk after a not null padding byte is not read"
fi

run_bwfmetaedit --IART="iart_string" "${test}/padding.wav"
if [ -n "$(xxd -p "${test}/padding.wav" | tr -d '\n' | grep "514c495354")" ] ; then
    error "${test}/padding" "padding byte is still not null after saving"
fi

run_bwfmetaedit --out-core "${test}/padding.wav"
if ! contains "iart_string" "${cmd_stdout}" || ! contains "Padding Byte." "${cmd_stdout}" ; then
    error "${test}/padding" "wrong content after saving"
fi

rm -fr "${test}"

exit ${status}
