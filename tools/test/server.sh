#!/bin/sh
# Test servers for tools/test, run on this machine (Dolphin's Wii reaches
# them through the host's network): each one can be switched on and off
# while a scenario runs ("host spegni smb" in a scenario).
#
#   sh tools/test/server.sh accendi <nome>   start   (web, smb, ftp, dlna, tutti)
#   sh tools/test/server.sh spegni  <nome>   stop
#   sh tools/test/server.sh stato            which ones are running
#   sh tools/test/server.sh lenta smb <ms>   every SMB answer waits ms (0: normal)
#   sh tools/test/server.sh modo radio <m>   live radio: normal, stall, drop, dropoff, off (radio_live.py)
#   sh tools/test/server.sh modo web <m>     web: normal, muto (takes the connection, never answers), ferma (stops sending, keeps it open)
#   sh tools/test/server.sh modo riitube <m> riitube: veloce (all at once, as the real one), lento (1.5x the bit rate)
#   sh tools/test/server.sh socket           TCP connections open in Dolphin (leak check)
#
# All of them serve the same folder of test media, $MEDIA (make_media.sh):
#   web   http://HOST:8080/          (web_range.py: python3 http.server with byte ranges)
#   smb   //HOST/prova, user wii / password wii (smbd, SMB2/SMB3 and SMB1)
#   ftp   ftp://HOST:2121/, user anonymous (any password), passive ports 30000-30009 (vsftpd)
#   radio http://HOST:8090/live      (radio_live.py: a live station, never ends)
#   riitube http://HOST:8095/wiimc/  (riitube_finto.py: lists and videos as RiiTube)
#   dlna  "Prove WiiMC", port 8200   (minidlnad, + ssdp_risposta.py for Dolphin)
# HOST is this machine's address (prova.py puts it in place of @HOST@).
# Everything they write (configurations, logs, pids) goes to $RUN.
# The packages: apt-get install samba minidlna vsftpd (Docker Hub is not
# reachable from the cloud sessions, so no containers).
# every server in its own session (setsid): smbd, when it stops, signals its
# whole process group, and that stopped prova.py with it
MEDIA=${MEDIA:-/srv/prove-media}
RUN=${RUN:-/tmp/wiimc-test-server}
mkdir -p "$RUN"

pidof_service() { [ -f "$RUN/$1.pid" ] && kill -0 "$(cat "$RUN/$1.pid")" 2>/dev/null && cat "$RUN/$1.pid"; }

start() {
	[ -d "$MEDIA" ] || { echo "manca $MEDIA: sh tools/test/make_media.sh"; return 1; }
	if pidof_service "$1" >/dev/null; then echo "$1 gia' acceso"; return 0; fi
	case "$1" in
	web)
		echo normal > "$RUN/web.mode"
		setsid python3 "$(dirname "$0")/web_range.py" "$MEDIA" 8080 "$RUN/web.mode" > "$RUN/web.log" 2>&1 &   # http.server + byte ranges
		echo $! > "$RUN/web.pid" ;;
	riitube)
		# as RiiTube for WiiMC: list in "[Playlist]", video after a wait,
		# no length, no byte ranges, closed at its end (riitube_finto.py)
		echo veloce > "$RUN/riitube.mode"
		setsid python3 "$(dirname "$0")/riitube_finto.py" /srv/prove-extra/riitube.mp4 8095 \
			"$(hostname -I | awk '{print $1}')" "$RUN/riitube.mode" 6 > "$RUN/riitube.log" 2>&1 &
		echo $! > "$RUN/riitube.pid" ;;
	radio)
		echo normal > "$RUN/radio.mode"
		setsid python3 "$(dirname "$0")/radio_live.py" "$MEDIA/Musica/tono-440.mp3" "$RUN/radio.mode" 8090 > "$RUN/radio.log" 2>&1 &
		echo $! > "$RUN/radio.pid" ;;
	smb)
		mkdir -p "$RUN/smb"
		cat > "$RUN/smb.conf" <<EOF
[global]
	server role = standalone server
	map to guest = Bad User
	guest account = nobody
	server min protocol = NT1
	smb ports = 4450
	pid directory = $RUN/smb
	lock directory = $RUN/smb
	state directory = $RUN/smb
	cache directory = $RUN/smb
	private dir = $RUN/smb
	ncalrpc dir = $RUN/smb/ncalrpc
	log file = $RUN/smb.log
	disable spoolss = yes
	server signing = disabled
	restrict anonymous = 0
	load printers = no
[prova]
	path = $MEDIA
	valid users = wii
	read only = yes
	browseable = yes
EOF
		# user wii / password wii (libsmb2 signs even a guest session, and
		# Samba 4 refuses that: a share with a user is also what most people have)
		id wii >/dev/null 2>&1 || useradd -M -s /usr/sbin/nologin wii
		printf 'wii\nwii\n' | smbpasswd -c "$RUN/smb.conf" -s -a wii >/dev/null
		setsid smbd --foreground --no-process-group -s "$RUN/smb.conf" > "$RUN/smbd.out" 2>&1 &
		echo $! > "$RUN/smb.pid"
		# WiiMC+ connects to 445: a proxy that "lenta smb <ms>" can slow down
		echo 0 > "$RUN/smb.delay"
		setsid python3 "$(dirname "$0")/proxy_lento.py" 445 4450 "$RUN/smb.delay" > "$RUN/proxy.log" 2>&1 &
		echo $! > "$RUN/smb-proxy.pid" ;;
	ftp)
		mkdir -p "$RUN/ftp-empty"
		cat > "$RUN/vsftpd.conf" <<EOF
listen=YES
listen_port=2121
anonymous_enable=YES
anon_root=$MEDIA
no_anon_password=YES
local_enable=NO
write_enable=NO
pasv_enable=YES
pasv_min_port=30000
pasv_max_port=30009
secure_chroot_dir=$RUN/ftp-empty
seccomp_sandbox=NO
background=NO
xferlog_enable=YES
vsftpd_log_file=$RUN/ftp.log
EOF
		setsid vsftpd "$RUN/vsftpd.conf" > "$RUN/vsftpd.out" 2>&1 &
		echo $! > "$RUN/ftp.pid" ;;
	dlna)
		mkdir -p "$RUN/dlna"
		cat > "$RUN/minidlna.conf" <<EOF
media_dir=$MEDIA
friendly_name=Prove WiiMC
port=8200
db_dir=$RUN/dlna
log_dir=$RUN/dlna
inotify=no
notify_interval=30
EOF
		# the minidlnad of the scenario before may still be saying goodbye
		# on port 8200: the new one would not start
		for _ in 1 2 3 4 5 6 7 8 9 10; do ss -ltn | grep -q ':8200 ' || break; sleep 0.5; done
		setsid minidlnad -d -R -f "$RUN/minidlna.conf" -P "$RUN/dlna/pid" > "$RUN/dlna.log" 2>&1 &
		echo $! > "$RUN/dlna.pid"
		# in Dolphin the console's search never reaches minidlna: answer it
		setsid python3 "$(dirname "$0")/ssdp_risposta.py" "$(hostname -I | awk '{print $1}')" > "$RUN/ssdp.log" 2>&1 &
		echo $! > "$RUN/ssdp.pid" ;;
	tutti)
		for s in web smb ftp dlna; do start $s; done; return ;;
	*) echo "server sconosciuto: $1 (web, smb, ftp, dlna, tutti)"; return 1 ;;
	esac
	sleep 1
	pidof_service "$1" >/dev/null && { echo "$1 acceso"; return 0; }
	# the one of the scenario before may still be closing (port, pid file):
	# once more after a moment
	if [ -z "$RETRYING" ]; then
		sleep 3
		RETRYING=1 start "$1"
		return
	fi
	echo "$1 non parte, vedi $RUN"; return 1
}

stop() {
	if [ "$1" = tutti ]; then for s in web smb ftp dlna; do stop $s; done; return; fi
	[ "$1" = smb ] && [ -f "$RUN/smb-proxy.pid" ] && { kill "$(cat "$RUN/smb-proxy.pid")" 2>/dev/null; rm -f "$RUN/smb-proxy.pid"; }
	[ "$1" = dlna ] && [ -f "$RUN/ssdp.pid" ] && { kill "$(cat "$RUN/ssdp.pid")" 2>/dev/null; rm -f "$RUN/ssdp.pid"; }
	p=$(pidof_service "$1") || { echo "$1 gia' spento"; return 0; }
	kill "$p" 2>/dev/null
	for _ in 1 2 3 4 5; do kill -0 "$p" 2>/dev/null || break; sleep 1; done
	kill -9 "$p" 2>/dev/null
	rm -f "$RUN/$1.pid"
	echo "$1 spento"
}

case "$1" in
	accendi) start "$2" ;;
	spegni) stop "$2" ;;
	lenta) # lenta smb <ms>: every answer of the server waits ms (0: normal)
		[ "$2" = smb ] || { echo "solo smb puo' essere lento"; exit 1; }
		echo "${3:-0}" > "$RUN/smb.delay"; echo "smb lento: ${3:-0} ms" ;;
	modo) # modo radio <m>: normal, stall, drop, dropoff, off; modo web <m>: normal, muto, ferma
		[ "$2" = radio ] || [ "$2" = web ] || [ "$2" = riitube ] || { echo "solo radio, web e riitube hanno un modo"; exit 1; }
		echo "${3:-normal}" > "$RUN/$2.mode"; echo "$2: ${3:-normal}" ;;
	socket) # how many TCP connections Dolphin (the emulated Wii) has open now
		n=$(ss -tnp 2>/dev/null | grep -c dolphin); echo "socket aperti da Dolphin: $n" ;;
	dlna-cambia) # dlna-cambia piu|meno: a video more (or less) in Video, minidlna reads its folders again
		if [ "$2" = piu ]; then cp "$MEDIA/Video/contatore.avi" "$MEDIA/Video/nuovo.avi"; else rm -f "$MEDIA/Video/nuovo.avi"; fi
		stop dlna >/dev/null; start dlna; echo "dlna: Video cambiata ($2)" ;;
	stato) for s in web smb ftp dlna radio riitube; do pidof_service $s >/dev/null && echo "$s acceso" || echo "$s spento"; done ;;
	*) sed -n '2,20p' "$0"; exit 2 ;;
esac
