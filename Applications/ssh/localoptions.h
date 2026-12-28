#define DROPBEAR_REEXEC 0
#define DROPBEAR_CLI_LOCALTCPFWD 0
#define DROPBEAR_CLI_REMOTETCPFWD 0
#define DROPBEAR_SVR_LOCALTCPFWD 0
#define DROPBEAR_SVR_REMOTETCPFWD 0
#define DROPBEAR_SVR_LOCALSTREAMFWD 0
#define DROPBEAR_SVR_AGENTFWD 0
#define DROPBEAR_CLI_AGENTFWD 0
#define DROPBEAR_CLI_PROXYCMD 0
#define DROPBEAR_CLI_NETCAT 0
#define DROPBEAR_USER_ALGO_LIST 0
#define DROPBEAR_AES128 0
#define DROPBEAR_RSA 0
#define DROPBEAR_ECDSA 0
#define DROPBEAR_SK_KEYS 0
#define DROPBEAR_DH_GROUP14_SHA256 0
#define DROPBEAR_DH_GROUP1_CLIENTONLY 0
#define DROPBEAR_SNTRUP761 0
#define DROPBEAR_MLKEM768 0
#define DROPBEAR_ECDH 0
#define DROPBEAR_SVR_PUBKEY_OPTIONS 1
#define DEFAULT_RECV_WINDOW 8192
#define RECV_MAX_PAYLOAD_LEN 32768
#define TRANS_MAX_PAYLOAD_LEN 4096
/* The server */
#define ED25519_PRIV_FILENAME "/etc/sshd.key"
#define DROPBEAR_PIDFILE "/var/run/sshd.pid"
#define DEFAULT_PATH "/bin:/usr/bin:/usr/games"
#define DEFAULT_ROOT_PATH "/bin:/usr/bin:/usr/games"
#define DROPBEAR_SFTPSERVER 1
#define SFTPSERVER_PATH "/bin/sftp-server"
/* scp starts this */
#define DROPBEAR_PATH_SSH_PROGRAM "/bin/ssh"
#define INETD_MODE 0
/* Still logging in. That takes seconds when several windows are opened at once, and
   one more is cut off without a word: so as many as there are windows */
#define MAX_UNAUTH_PER_IP 4
#define MAX_UNAUTH_CLIENTS 5
#define MAX_AUTH_TRIES 4
