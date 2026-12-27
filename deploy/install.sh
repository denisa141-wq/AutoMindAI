#!/usr/bin/env bash
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
SOURCE_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
DRY_RUN=0
WORKSPACE="/srv/automindai-workspace"
CLIENT_USER="${SUDO_USER:-}"
MIN_BUILD_MEMORY_MIB=512
BUILD_DIR=""
BACKUP_DIR=""
OLD_BINARY=0
OLD_UNIT=0
OLD_ENV=0
SERVICE_WAS_ACTIVE=0
SERVICE_WAS_ENABLED=0

usage() {
  cat <<'EOF'
AutoMindAI DevAgent Linux installer

Usage: sudo deploy/install.sh [options]

Options:
  --dry-run              Audit the host and print the installation plan only.
  --workspace PATH       Workspace path (default: /srv/automindai-workspace).
  --client-user USER     Local account allowed to use the IPC socket.
  --help                 Show this help.

The installer only installs missing required packages. It does not run
apt upgrade, add repositories, install desktop applications, or configure
third-party autostart entries.
EOF
}

while (($#)); do
  case "$1" in
    --dry-run) DRY_RUN=1 ;;
    --workspace) shift; WORKSPACE="${1:?missing workspace path}" ;;
    --client-user) shift; CLIENT_USER="${1:?missing client user}" ;;
    --help|-h) usage; exit 0 ;;
    *) echo "Unknown option: $1" >&2; usage >&2; exit 2 ;;
  esac
  shift
done

log() { printf '[AutoMindAI installer] %s\n' "$*"; }
die() { log "ERROR: $*"; exit 1; }
validate_workspace_path() {
  # Only allow one dedicated child directory under /srv. This prevents a
  # caller-supplied path such as /, /home, /var, or a symlink from being
  # recursively or accidentally reassigned to the service account.
  [[ "$WORKSPACE" =~ ^/srv/[A-Za-z0-9][A-Za-z0-9._-]*$ ]] ||
    die "Workspace must be a dedicated direct child of /srv (for example /srv/automindai-workspace)."
  [[ -d /srv && ! -L /srv ]] || die "/srv must be an existing real directory, not a symlink."
  [[ ! -L "$WORKSPACE" ]] || die "Workspace path must not be a symlink: $WORKSPACE"
  if [[ -e "$WORKSPACE" && ! -d "$WORKSPACE" ]]; then
    die "Workspace path exists but is not a directory: $WORKSPACE"
  fi
}
validate_workspace_path
version_ge() {
  [[ "$(printf '%s\n%s\n' "$2" "$1" | sort -V | head -n1)" == "$2" ]]
}
package_installed() {
  [[ "$(dpkg-query -W -f='${db:Status-Status}' "$1" 2>/dev/null || true)" == "installed" ]]
}
available_memory_mib() {
  awk '/MemAvailable:/ { print int($2 / 1024); exit }' /proc/meminfo
}
rollback() {
  local status=$?
  if ((status != 0)) && [[ -n "$BACKUP_DIR" && -d "$BACKUP_DIR" ]]; then
    log "Installation failed; attempting to restore previous executable and service configuration."
    if ((OLD_BINARY)) && [[ -f "$BACKUP_DIR/automindai-devagent" ]]; then
      install -m 0755 "$BACKUP_DIR/automindai-devagent" /usr/local/bin/automindai-devagent || true
    fi
    if ((OLD_UNIT)) && [[ -f "$BACKUP_DIR/automindai-devagent.service" ]]; then
      install -m 0644 "$BACKUP_DIR/automindai-devagent.service" /etc/systemd/system/automindai-devagent.service || true
    fi
    if ((OLD_ENV)) && [[ -f "$BACKUP_DIR/automindai-devagent.env" ]]; then
      install -m 0600 "$BACKUP_DIR/automindai-devagent.env" /etc/default/automindai-devagent || true
    fi
    if ((!OLD_BINARY)); then rm -f /usr/local/bin/automindai-devagent; fi
    if ((!OLD_UNIT)); then rm -f /etc/systemd/system/automindai-devagent.service; fi
    if ((!OLD_ENV)); then rm -f /etc/default/automindai-devagent; fi
    systemctl daemon-reload >/dev/null 2>&1 || true
    if ((SERVICE_WAS_ENABLED)); then systemctl enable automindai-devagent.service >/dev/null 2>&1 || true; else systemctl disable automindai-devagent.service >/dev/null 2>&1 || true; fi
    if ((SERVICE_WAS_ACTIVE)); then systemctl restart automindai-devagent.service >/dev/null 2>&1 || true; else systemctl stop automindai-devagent.service >/dev/null 2>&1 || true; fi
    log "Rollback files retained at $BACKUP_DIR"
  fi
  if [[ -n "$BUILD_DIR" && -d "$BUILD_DIR" ]]; then
    if ((status == 0)); then rm -rf -- "$BUILD_DIR"; else log "Build directory retained for diagnosis: $BUILD_DIR"; fi
  fi
  exit "$status"
}
trap rollback EXIT

[[ -f "$SOURCE_ROOT/CMakeLists.txt" ]] || die "Run this installer from a complete AutoMindAI-DevAgent source tree."
[[ -f "$SOURCE_ROOT/deploy/systemd/automindai-devagent.service" ]] || die "Missing systemd unit template."
[[ -r /etc/os-release ]] || die "Cannot identify the operating system."
# shellcheck disable=SC1091
. /etc/os-release
case "${ID:-}" in
  ubuntu)
    version_ge "${VERSION_ID:-0}" "22.04" || die "Ubuntu 22.04 or newer is required."
    ;;
  debian)
    version_ge "${VERSION_ID:-0}" "12" || die "Debian 12 or newer is required."
    ;;
  *)
    die "Unsupported Linux distribution: ${ID:-unknown}. Supported: Ubuntu 22.04+ and Debian 12+."
    ;;
esac

ARCH="$(uname -m)"
case "$ARCH" in x86_64|aarch64|arm64) ;; *) die "Unsupported CPU architecture: $ARCH" ;; esac
command -v systemctl >/dev/null 2>&1 || die "systemctl is required for the Linux service installation."
[[ -d /run/systemd/system ]] || die "systemd is not running as PID 1; refusing to install a service that cannot be started."

log "Host: ${PRETTY_NAME:-$ID} / $ARCH"
log "Checking existing toolchain and dependencies."

REQUIRED_PACKAGES=(build-essential cmake libsqlite3-dev git)
MISSING_PACKAGES=()
for package in "${REQUIRED_PACKAGES[@]}"; do
  if package_installed "$package"; then
    log "present: $package"
  else
    MISSING_PACKAGES+=("$package")
    log "missing: $package"
  fi
done

if ((DRY_RUN)); then
  DRY_MEMORY_MIB="$(available_memory_mib)"
  log "Available RAM now: ${DRY_MEMORY_MIB} MiB (minimum build reserve: ${MIN_BUILD_MEMORY_MIB} MiB)."
  if ((DRY_MEMORY_MIB < MIN_BUILD_MEMORY_MIB)); then
    log "WARNING: installation build will be refused until more RAM is available."
  fi
  DRY_BUILD_CONFLICTS="$(pgrep -af 'gradle-wrapper.jar|org.gradle.launcher.daemon.bootstrap.GradleDaemon|KotlinCompileDaemon|cc1plus|cmake --build|ninja -C' | grep -v 'pgrep -af' || true)"
  if [[ -n "$DRY_BUILD_CONFLICTS" ]]; then
    log "WARNING: competing build processes are active; installation must wait."
    printf '%s\n' "$DRY_BUILD_CONFLICTS"
  else
    log "No competing build processes detected."
  fi
  log "Dry-run: no packages, files, users, services, or system settings will be changed."
  if (("${#MISSING_PACKAGES[@]}" > 0)); then
    log "Packages to install: ${MISSING_PACKAGES[*]}"
  else
    log "No required OS packages are missing."
  fi
  for tool in cmake g++ make git; do
    if command -v "$tool" >/dev/null 2>&1; then log "tool found: $tool"; else log "tool not currently available: $tool"; fi
  done
  if command -v cmake >/dev/null 2>&1; then
    CMAKE_VERSION="$(cmake --version | awk 'NR==1 {print $3}')"
    version_ge "$CMAKE_VERSION" "3.20" || log "CMake $CMAKE_VERSION is too old; package installation is required."
  fi
  log "Planned build: CMake Release, one worker; full CTest suite; then install and systemd health check."
  exit 0
fi

((EUID == 0)) || die "Run as root (normally: sudo deploy/install.sh)."
[[ -x "$(command -v apt-get || true)" ]] || die "apt-get is required on supported distributions."

if (("${#MISSING_PACKAGES[@]}" > 0)); then
  log "Refreshing configured APT indexes; no repositories will be added."
  apt-get update
  log "Installing only missing packages: ${MISSING_PACKAGES[*]}"
  DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${MISSING_PACKAGES[@]}"
fi

for tool in cmake g++ make git; do
  command -v "$tool" >/dev/null 2>&1 || die "Required tool is still unavailable after dependency preparation: $tool"
done
CMAKE_VERSION="$(cmake --version | awk 'NR==1 {print $3}')"
GXX_VERSION="$(g++ -dumpversion)"
version_ge "$CMAKE_VERSION" "3.20" || die "CMake >= 3.20 required; found $CMAKE_VERSION."
version_ge "$GXX_VERSION" "10" || die "GCC >= 10 required for C++20; found $GXX_VERSION."
[[ -f /usr/include/sqlite3.h ]] || die "SQLite development header is missing after package preparation."

BUILD_CONFLICTS="$(pgrep -af 'gradle-wrapper.jar|org.gradle.launcher.daemon.bootstrap.GradleDaemon|KotlinCompileDaemon|cc1plus|cmake --build|ninja -C' | grep -v 'pgrep -af' || true)"
[[ -z "$BUILD_CONFLICTS" ]] || die "Another resource-intensive build is active; wait for it to finish before installing:\n$BUILD_CONFLICTS"
MEMORY_MIB="$(available_memory_mib)"
log "Available memory: ${MEMORY_MIB} MiB."
((MEMORY_MIB >= MIN_BUILD_MEMORY_MIB)) || die "Only ${MEMORY_MIB} MiB RAM is available. Wait for idle capacity; at least ${MIN_BUILD_MEMORY_MIB} MiB is required."
FREE_KIB="$(df -Pk "$SOURCE_ROOT" | awk 'NR==2 {print $4}')"
((FREE_KIB >= 1048576)) || die "At least 1 GiB of free disk space is required for a clean build."

if [[ -z "$CLIENT_USER" ]]; then
  if [[ -n "${SUDO_UID:-}" ]]; then CLIENT_USER="$(getent passwd "$SUDO_UID" | cut -d: -f1)"; fi
fi
CLIENT_USER="${CLIENT_USER:-root}"
CLIENT_UID="$(id -u "$CLIENT_USER" 2>/dev/null)" || die "Client account does not exist: $CLIENT_USER"
log "IPC client account: $CLIENT_USER (uid=$CLIENT_UID)."

if ! getent group automindai >/dev/null; then
  groupadd --system automindai
fi
if ! id automindai >/dev/null 2>&1; then
  useradd --system --gid automindai --home-dir /var/lib/automindai-devagent --no-create-home --shell /usr/sbin/nologin automindai
fi
if [[ "$CLIENT_UID" != "0" ]] && ! id -nG "$CLIENT_USER" | tr " " "\n" | grep -Fxq automindai; then
  usermod -aG automindai "$CLIENT_USER"
  log "Added $CLIENT_USER to the automindai IPC group; a new login session is required for group membership to take effect."
fi

mkdir -p "$WORKSPACE"
chown automindai:automindai "$WORKSPACE"
chmod 0750 "$WORKSPACE"

BUILD_DIR="$(mktemp -d /var/tmp/automindai-devagent-build.XXXXXX)"
log "Configuring clean Release build in $BUILD_DIR."
cmake -S "$SOURCE_ROOT" -B "$BUILD_DIR" -DAUTOMINDAI_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
log "Building sequentially to protect server memory."
cmake --build "$BUILD_DIR" --parallel 1
log "Running the complete test suite sequentially."
ctest --test-dir "$BUILD_DIR" --output-on-failure --parallel 1

systemctl is-active --quiet automindai-devagent.service && SERVICE_WAS_ACTIVE=1 || true
systemctl is-enabled --quiet automindai-devagent.service && SERVICE_WAS_ENABLED=1 || true
BACKUP_DIR="/var/backups/automindai-devagent/install-$(date -u +%Y%m%dT%H%M%SZ)"
mkdir -p "$BACKUP_DIR"
chmod 0700 "$BACKUP_DIR"
if [[ -f /usr/local/bin/automindai-devagent ]]; then
  cp -a /usr/local/bin/automindai-devagent "$BACKUP_DIR/automindai-devagent"
  OLD_BINARY=1
fi
if [[ -f /etc/systemd/system/automindai-devagent.service ]]; then
  cp -a /etc/systemd/system/automindai-devagent.service "$BACKUP_DIR/automindai-devagent.service"
  OLD_UNIT=1
elif [[ -f /usr/local/lib/systemd/system/automindai-devagent.service ]]; then
  cp -a /usr/local/lib/systemd/system/automindai-devagent.service "$BACKUP_DIR/automindai-devagent.service"
  OLD_UNIT=1
fi
if [[ -f /etc/default/automindai-devagent ]]; then
  cp -a /etc/default/automindai-devagent "$BACKUP_DIR/automindai-devagent.env"
  OLD_ENV=1
fi

log "Installing verified build artifacts."
DESTDIR="$BUILD_DIR/stage" cmake --install "$BUILD_DIR" --prefix /usr/local
[[ -d "$BUILD_DIR/stage/usr/local" ]] || die "CMake install staging directory is missing."
cp -a "$BUILD_DIR/stage/usr/local/." /usr/local/
install -d -m 0755 /etc/systemd/system /etc/default
sed "s|^ReadWritePaths=/srv/automindai-workspace$|ReadWritePaths=$WORKSPACE|" \
  "$SOURCE_ROOT/deploy/systemd/automindai-devagent.service" > "$BUILD_DIR/automindai-devagent.service"
grep -Fqx "ReadWritePaths=$WORKSPACE" "$BUILD_DIR/automindai-devagent.service" ||
  die "Could not configure the service write boundary for the selected workspace."
install -m 0644 "$BUILD_DIR/automindai-devagent.service" /etc/systemd/system/automindai-devagent.service
cat > /etc/default/automindai-devagent <<EOF
AUTOMINDAI_CLIENT_UID=$CLIENT_UID
AUTOMINDAI_WORKSPACE=$WORKSPACE
EOF
chmod 0600 /etc/default/automindai-devagent
install -d -o automindai -g automindai -m 0700 /var/lib/automindai-devagent
/usr/local/bin/automindai-devagent --version

systemctl daemon-reload
systemctl enable automindai-devagent.service
systemctl restart automindai-devagent.service
systemctl is-active --quiet automindai-devagent.service || die "systemd did not report the DevAgent as active."
systemctl --no-pager --full status automindai-devagent.service || true

log "Installation and service health check completed."
log "Backup: $BACKUP_DIR"
log "Workspace: $WORKSPACE"
log "To inspect logs: journalctl -u automindai-devagent -n 100 --no-pager"
