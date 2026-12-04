#!/usr/bin/env bash
# Tạo include/ca_cert.h từ chuỗi chứng chỉ mà máy chủ gửi về (cần openssl và mạng).
#   CA_CERT       : chứng chỉ cuối chuỗi của Broker TLS (CA tin cậy cho Broker)
#   CA_CERT_WRONG : chứng chỉ cuối chuỗi của một máy chủ KHÁC (dùng để thử CA không phù hợp)
# Dùng: tools/gen_ca_cert.sh [broker_host] [broker_port] [wrong_host] [wrong_port]
set -euo pipefail

BROKER_HOST="${1:-demo.thingsboard.io}"
BROKER_PORT="${2:-8883}"
WRONG_HOST="${3:-www.wikipedia.org}"
WRONG_PORT="${4:-443}"
OUT="$(dirname "$0")/../include/ca_cert.h"
TMP="$(mktemp)"
trap 'rm -f "$TMP"' EXIT

last_cert() {
    timeout 15 openssl s_client -showcerts -servername "$1" -connect "$1:$2" </dev/null 2>/dev/null |
        awk '/-----BEGIN CERTIFICATE-----/{buf=""; inb=1} inb{buf=buf $0 "\n"} /-----END CERTIFICATE-----/{inb=0; last=buf} END{printf "%s", last}'
}

emit() {  # $1=tên biến  $2=host  $3=port
    local pem
    pem="$(last_cert "$2" "$3")"
    [ -n "$pem" ] || { echo "Khong lay duoc chung chi tu $2:$3" >&2; exit 1; }
    printf '// %s:%s\n// %s\n// %s\n' "$2" "$3" \
        "$(printf '%s\n' "$pem" | openssl x509 -noout -subject)" \
        "$(printf '%s\n' "$pem" | openssl x509 -noout -issuer -enddate | tr '\n' ' ')"
    printf 'static const char %s[] = R"EOF(\n%s)EOF";\n\n' "$1" "$pem"
}

{
    echo '#pragma once'
    echo '// Tạo tự động bởi tools/gen_ca_cert.sh. Chỉ chứa chứng chỉ công khai, không phải bí mật.'
    echo
    emit CA_CERT "$BROKER_HOST" "$BROKER_PORT"
    emit CA_CERT_WRONG "$WRONG_HOST" "$WRONG_PORT"
} > "$TMP"
mv "$TMP" "$OUT"
trap - EXIT
echo "Da ghi $OUT"
