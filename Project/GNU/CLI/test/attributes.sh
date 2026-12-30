#!/usr/bin/env bash

script_path="${PWD}/test"
. ${script_path}/helpers.sh

test="attributes"

mkdir -p "${test}/links" || fatal "internal" "mkdir failed"

ffmpeg -nostdin -f lavfi -i anoisesrc=duration=2 ${test}/original.wav >/dev/null 2>&1 || fatal "internal" "ffmpeg command failed"

# permissions, as displayed by ls
permissions() {
    ls -l "${1}" | cut -c1-10
}

# permissions are kept
for mode in 640 600 664 ; do
    testfile="${test}/${mode}.wav"
    cp "${test}/original.wav" "${testfile}"
    chmod ${mode} "${testfile}"
    expected="$(permissions "${testfile}")"
    for option in --Description=description --IART=artist --IART=other ; do
        run_bwfmetaedit ${option} "${testfile}" || error "${test}/${mode}" "command failed"
        [ "$(permissions "${testfile}")" == "${expected}" ] || error "${test}/${mode}${option}" "permissions modified"
    done
    [ ! -e "${testfile}.tmp" ] || error "${test}/${mode}" "temporary file not removed"
done

# read only file: it can be read without error, and is not modified
testfile="${test}/readonly.wav"
cp "${test}/original.wav" "${testfile}"
chmod 440 "${testfile}"
if [ ! -w "${testfile}" ] ; then # permissions are ignored for the administrator
    run_bwfmetaedit --out-core "${testfile}" || error "${test}/readonly" "error without modification"
    for option in --IART=artist --write-encoding ; do
        run_bwfmetaedit ${option} "${testfile}" && error "${test}/readonly${option}" "modification accepted"
        cmp -s "${test}/original.wav" "${testfile}" || error "${test}/readonly${option}" "file modified"
    done
fi

# symbolic links are kept, the target is modified: same directory, other directory, link to a link
cp "${test}/original.wav" "${test}/target.wav"
chmod 640 "${test}/target.wav"
ln -s target.wav "${test}/link.wav"
ln -s ../target.wav "${test}/links/link.wav"
ln -s link.wav "${test}/links/link2.wav"
count=0
for link in link.wav links/link.wav links/link2.wav ; do
    count=$((count+1))
    for option in --IART=artist${count} --Description=$(printf "%0$((count*50))d" 0) ; do
        run_bwfmetaedit ${option} "${test}/${link}" || error "${test}/${link}" "command failed"
        [ -L "${test}/${link}" ] || error "${test}/${link}" "link replaced by a file"
    done
    run_bwfmetaedit --out-core "${test}/target.wav"
    contains "artist${count}" "${cmd_stdout}" || error "${test}/${link}" "target of the link not modified"
    [ "$(permissions "${test}/target.wav")" == "-rw-r-----" ] || error "${test}/${link}" "permissions of the target modified"
done
[ -z "$(find "${test}" -name '*.tmp')" ] || error "${test}/links" "temporary file not removed"

rm -fr "${test}"

exit ${status}
