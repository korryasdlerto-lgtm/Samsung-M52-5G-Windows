#!/bin/bash
# usage: U=user K=known_hosts_file psu.sh IP 'powershell script'
IP=$1; E=$(printf '%s' "$2" | iconv -t UTF-16LE | base64 -w0)
for t in 1 2 3 4 5; do ssh -i ~/.ssh/m52_ed25519 -o BatchMode=yes -o StrictHostKeyChecking=yes -o ConnectTimeout=15 -o UserKnownHostsFile=${K:?set K to the known_hosts file} "${U:?set U to the Windows user}@$IP" "powershell -NoProfile -EncodedCommand $E" 2>&1 | iconv -c -f cp866 -t utf-8 | grep -v CLIXML | grep -v "^<Objs" | grep -v '^\s*$'; [ ${PIPESTATUS[0]} -ne 255 ] && break; sleep 5; done
