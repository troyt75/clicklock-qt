#include <libudev.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <cerrno>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

static volatile sig_atomic_t running = 1;
static void stopSignal(int) { running = 0; }

struct Config {
    int physicalLeft = BTN_RIGHT;
    int physicalRight = BTN_LEFT;
    // 0 means follow whichever physical button is mapped to logical left click.
    int clickLockButton = 0;
    int holdMs = 500;
};

static Config readConfig(const char *path) {
    Config c;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        auto p = line.find('=');
        if (p == std::string::npos || line.empty() || line[0] == '#') continue;
        std::string k = line.substr(0, p), v = line.substr(p + 1);
        try {
            int n = std::stoi(v);
            if (k == "physical_left") c.physicalLeft = n;
            else if (k == "physical_right") c.physicalRight = n;
            else if (k == "clicklock_button") c.clickLockButton = n;
            else if (k == "hold_ms") c.holdMs = n;
        } catch (...) {}
    }
    if (c.holdMs < 100) c.holdMs = 100;
    if (c.holdMs > 5000) c.holdMs = 5000;
    return c;
}

static bool bit(const unsigned long *bits, int n) { return bits[n / (8 * sizeof(unsigned long))] & (1UL << (n % (8 * sizeof(unsigned long)))); }
static void emitEvent(int fd, unsigned short type, unsigned short code, int value) {
    input_event e{};
    timespec ts{}; clock_gettime(CLOCK_REALTIME, &ts);
    e.time.tv_sec = ts.tv_sec; e.time.tv_usec = ts.tv_nsec / 1000;
    e.type = type; e.code = code; e.value = value;
    (void)::write(fd, &e, sizeof(e));
}

static int createVirtualMouse() {
    int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0) { std::cerr << "Cannot open /dev/uinput: " << strerror(errno) << '\n'; return -1; }
    ioctl(fd, UI_SET_PROPBIT, INPUT_PROP_POINTER);
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_EVBIT, EV_REL);
    ioctl(fd, UI_SET_EVBIT, EV_MSC);
    for (int b = BTN_LEFT; b <= BTN_TASK; ++b) ioctl(fd, UI_SET_KEYBIT, b);
    ioctl(fd, UI_SET_RELBIT, REL_X); ioctl(fd, UI_SET_RELBIT, REL_Y);
    ioctl(fd, UI_SET_RELBIT, REL_WHEEL); ioctl(fd, UI_SET_RELBIT, REL_HWHEEL);
#ifdef REL_WHEEL_HI_RES
    ioctl(fd, UI_SET_RELBIT, REL_WHEEL_HI_RES); ioctl(fd, UI_SET_RELBIT, REL_HWHEEL_HI_RES);
#endif
    ioctl(fd, UI_SET_MSCBIT, MSC_SCAN);
    uinput_setup setup{};
    setup.id.bustype = BUS_VIRTUAL; setup.id.vendor = 0xCAFE; setup.id.product = 0xC10C; setup.id.version = 1;
    std::strncpy(setup.name, "ClickLock Qt Virtual Mouse", UINPUT_MAX_NAME_SIZE);
    if (ioctl(fd, UI_DEV_SETUP, &setup) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        std::cerr << "Cannot create virtual mouse: " << strerror(errno) << '\n'; close(fd); return -1;
    }
    usleep(250000);
    return fd;
}

struct Device { int fd; std::string path; };

static int openMouse(const char *path) {
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return -1;
    unsigned long ev[(EV_MAX / (8 * sizeof(unsigned long))) + 1]{};
    unsigned long key[(KEY_MAX / (8 * sizeof(unsigned long))) + 1]{};
    unsigned long rel[(REL_MAX / (8 * sizeof(unsigned long))) + 1]{};
    if (ioctl(fd, EVIOCGBIT(0, sizeof(ev)), ev) < 0 || !bit(ev, EV_KEY) || !bit(ev, EV_REL)) { close(fd); return -1; }
    ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key)), key);
    ioctl(fd, EVIOCGBIT(EV_REL, sizeof(rel)), rel);
    if (!bit(key, BTN_LEFT) || !bit(key, BTN_RIGHT) || (!bit(rel, REL_X) && !bit(rel, REL_Y))) { close(fd); return -1; }
    char name[256]{}; ioctl(fd, EVIOCGNAME(sizeof(name)), name);
    if (std::string(name).find("ClickLock Qt Virtual Mouse") != std::string::npos) { close(fd); return -1; }
    if (ioctl(fd, EVIOCGRAB, 1) < 0) { std::cerr << "Cannot grab " << path << ": " << strerror(errno) << '\n'; close(fd); return -1; }
    std::cout << "Using " << path << " (" << name << ")\n";
    return fd;
}

int main(int argc, char **argv) {
    if (geteuid() != 0) { std::cerr << "Run as root (normally through systemd).\n"; return 1; }
    Config cfg = readConfig(argc > 1 ? argv[1] : "/etc/clicklock-qt.conf");
    signal(SIGTERM, stopSignal); signal(SIGINT, stopSignal);
    int ufd = createVirtualMouse(); if (ufd < 0) return 1;

    udev *udevCtx = udev_new();
    udev_enumerate *en = udev_enumerate_new(udevCtx);
    udev_enumerate_add_match_subsystem(en, "input");
    udev_enumerate_add_match_sysname(en, "event*");
    udev_enumerate_scan_devices(en);
    std::vector<Device> devices;
    udev_list_entry *entry;
    udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(en)) {
        const char *syspath = udev_list_entry_get_name(entry);
        udev_device *d = udev_device_new_from_syspath(udevCtx, syspath);
        if (!d) continue;
        const char *mouse = udev_device_get_property_value(d, "ID_INPUT_MOUSE");
        const char *touch = udev_device_get_property_value(d, "ID_INPUT_TOUCHPAD");
        const char *node = udev_device_get_devnode(d);
        if (node && ((mouse && std::string(mouse) == "1") || (touch && std::string(touch) == "1"))) {
            int fd = openMouse(node); if (fd >= 0) devices.push_back({fd, node});
        }
        udev_device_unref(d);
    }
    udev_enumerate_unref(en);
    if (devices.empty()) std::cerr << "No compatible mouse devices found. Check udev ID_INPUT_MOUSE properties.\n";

    bool primaryDown = false, locked = false, unlockPress = false;
    timespec pressTime{};
    auto mapped = [&](int b) { if (b == BTN_LEFT) return cfg.physicalLeft; if (b == BTN_RIGHT) return cfg.physicalRight; return b; };
    auto elapsedMs = [&](const timespec &a, const timespec &b) { return (b.tv_sec-a.tv_sec)*1000LL + (b.tv_nsec-a.tv_nsec)/1000000LL; };

    while (running) {
        if (devices.empty()) { usleep(200000); continue; }
        std::vector<pollfd> pfds; for (auto &d : devices) pfds.push_back({d.fd, POLLIN, 0});
        int ready = poll(pfds.data(), pfds.size(), 250);
        if (ready <= 0) continue;
        for (size_t i=0; i<devices.size(); ++i) {
            if (!(pfds[i].revents & POLLIN)) continue;
            input_event ev{};
            while (read(devices[i].fd, &ev, sizeof(ev)) == sizeof(ev)) {
                if (ev.type == EV_KEY && (ev.code == BTN_LEFT || ev.code == BTN_RIGHT)) {
                    int outButton = mapped(ev.code);
                    const bool activatesClickLock = cfg.clickLockButton == 0
                        ? (outButton == BTN_LEFT)
                        : (ev.code == cfg.clickLockButton);
                    if (activatesClickLock) {
                        if (ev.value == 1) {
                            if (locked) { emitEvent(ufd, EV_KEY, outButton, 0); locked = false; unlockPress = true; }
                            else { primaryDown = true; clock_gettime(CLOCK_MONOTONIC, &pressTime); emitEvent(ufd, EV_KEY, outButton, 1); }
                        } else if (ev.value == 0) {
                            if (unlockPress) unlockPress = false;
                            else if (primaryDown) {
                                timespec now{}; clock_gettime(CLOCK_MONOTONIC, &now);
                                if (elapsedMs(pressTime, now) >= cfg.holdMs) locked = true;
                                else emitEvent(ufd, EV_KEY, outButton, 0);
                                primaryDown = false;
                            }
                        }
                    } else emitEvent(ufd, EV_KEY, outButton, ev.value);
                } else if (ev.type == EV_SYN) emitEvent(ufd, ev.type, ev.code, ev.value);
                else if (ev.type == EV_REL || ev.type == EV_MSC || ev.type == EV_KEY) emitEvent(ufd, ev.type, ev.code, ev.value);
            }
        }
    }
    if (primaryDown || locked) emitEvent(ufd, EV_KEY, mapped(cfg.clickLockButton), 0);
    for (auto &d : devices) { ioctl(d.fd, EVIOCGRAB, 0); close(d.fd); }
    ioctl(ufd, UI_DEV_DESTROY); close(ufd); udev_unref(udevCtx);
    return 0;
}
