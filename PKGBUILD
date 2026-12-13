# Maintainer: Local package build
pkgname=clicklock-qt
pkgver=0.3.0
pkgrel=1
pkgdesc="Qt6 tray application and evdev daemon for Windows-style mouse ClickLock"
arch=('x86_64')
license=('unknown')
depends=('qt6-base' 'systemd' 'systemd-libs' 'polkit')
makedepends=('cmake' 'pkgconf')
install=clicklock-qt.install
source=("clicklock-qt-${pkgver}.tar.gz")
sha256sums=('SKIP')

build() {
    cmake -S "${srcdir}/clicklock-qt" -B "${srcdir}/build" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr
    cmake --build "${srcdir}/build" --parallel
}

package() {
    DESTDIR="${pkgdir}" cmake --install "${srcdir}/build"

    install -Dm644 "${srcdir}/clicklock-qt/systemd/clicklock-qt.service" \
        "${pkgdir}/usr/lib/systemd/system/clicklock-qt.service"
    install -Dm644 "${srcdir}/clicklock-qt/packaging/clicklock-qt.desktop" \
        "${pkgdir}/usr/share/applications/clicklock-qt.desktop"
    install -Dm644 "${srcdir}/clicklock-qt/packaging/clicklock-qt-autostart.desktop" \
        "${pkgdir}/etc/xdg/autostart/clicklock-qt.desktop"
}
