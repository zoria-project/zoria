#!/bin/bash
# tool
function getFiles {
	local out=$(ls $1)
	echo $out
}
foo ()
{
  if [ -f "$1" ]
  then
    echo "error: no"
    exit 1
  fi
  x=`date`
  let x=1
  rm -f *.o
  cat a | while read l; do echo "$l"; done
}
cd /tmp
foo $@
