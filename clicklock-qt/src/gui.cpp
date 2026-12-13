#include <QApplication>
#include <QCloseEvent>
#include <QMenu>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QComboBox>
#include <QCheckBox>
#include <QAction>
#include <QStyle>
#include <QFile>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QFont>
#include <linux/input-event-codes.h>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

class Window final : public QWidget {
    Q_OBJECT
public:
    Window() {
        setWindowTitle("ClickLock Qt");
        setMinimumWidth(420);
        auto *root = new QVBoxLayout(this);
        auto *heading = new QLabel("ClickLock Qt");
        QFont f = heading->font(); f.setPointSize(19); f.setBold(true); heading->setFont(f);
        root->addWidget(heading);
        status = new QLabel("Checking service…");
        root->addWidget(status);

        auto *mappingBox = new QGroupBox("Mouse button mapping");
        auto *form = new QFormLayout(mappingBox);
        leftMap = new QComboBox(); rightMap = new QComboBox();
        addMappingChoices(leftMap); addMappingChoices(rightMap);
        leftMap->setCurrentIndex(1); rightMap->setCurrentIndex(0);
        form->addRow("Physical left button acts as:", leftMap);
        form->addRow("Physical right button acts as:", rightMap);
        root->addWidget(mappingBox);

        auto *lockBox = new QGroupBox("ClickLock");
        auto *lockForm = new QFormLayout(lockBox);
        lockButton = new QComboBox();
        lockButton->addItem("Left click (automatic)", 0);
        lockButton->addItem("Physical left button", BTN_LEFT);
        lockButton->addItem("Physical right button", BTN_RIGHT);
        lockButton->setCurrentIndex(0);
        hold = new QSpinBox(); hold->setRange(100, 5000); hold->setSingleStep(100); hold->setSuffix(" ms"); hold->setValue(500);
        lockForm->addRow("Activate ClickLock with:", lockButton);
        lockForm->addRow("Hold duration:", hold);
        root->addWidget(lockBox);

        auto *buttons = new QHBoxLayout();
        auto *apply = new QPushButton("Apply settings");
        auto *start = new QPushButton("Start service");
        auto *stop = new QPushButton("Stop service");
        buttons->addWidget(apply); buttons->addWidget(start); buttons->addWidget(stop);
        root->addLayout(buttons);
        boot = new QCheckBox("Start service automatically at boot");
        root->addWidget(boot);
        auto *note = new QLabel("The service intercepts supported mouse devices and forwards their input through a virtual mouse. Keep a keyboard available while testing.");
        note->setWordWrap(true); note->setStyleSheet("color: palette(mid); font-size: 11px;");
        root->addWidget(note);

        connect(apply, &QPushButton::clicked, this, [this] { if (saveConfig()) { if (isActive()) runPrivileged({"systemctl", "restart", "clicklock-qt.service"}); refreshStatus(); } });
        connect(start, &QPushButton::clicked, this, [this] { if (saveConfig()) { runPrivileged({"systemctl", "start", "clicklock-qt.service"}); refreshStatus(); } });
        connect(stop, &QPushButton::clicked, this, [this] { runPrivileged({"systemctl", "stop", "clicklock-qt.service"}); refreshStatus(); });
        connect(boot, &QCheckBox::toggled, this, [this](bool enabled) {
            if (updatingBoot) return;
            if (!runPrivileged({"systemctl", enabled ? "enable" : "disable", "clicklock-qt.service"})) {
                updatingBoot = true; boot->setChecked(!enabled); updatingBoot = false;
            }
        });

        loadSettings();
        setupTray();
        refreshBootStatus();
        timer = new QTimer(this); connect(timer, &QTimer::timeout, this, [this] { refreshStatus(); }); timer->start(2000);
        refreshStatus();
    }
private:
    QComboBox *leftMap{}, *rightMap{}, *lockButton{};
    QSpinBox *hold{};
    QLabel *status{};
    QTimer *timer{};
    QCheckBox *boot{};
    QSystemTrayIcon *tray{};
    bool updatingBoot = false;


    static void addMappingChoices(QComboBox *box) {
        box->addItem("Left click", BTN_LEFT);
        box->addItem("Right click", BTN_RIGHT);
    }
    bool isActive() const { return status->text() == "● Service running"; }
    bool runPrivileged(const QStringList &args) {
        QProcess p; p.start("pkexec", args); if (!p.waitForStarted(5000) || !p.waitForFinished(30000)) {
            QMessageBox::warning(this, "ClickLock Qt", "Could not run the privileged command. Make sure polkit and pkexec are installed."); return false;
        }
        if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
            QString detail = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
            QMessageBox::warning(this, "ClickLock Qt", detail.isEmpty() ? "The command failed or was cancelled." : detail); return false;
        }
        return true;
    }
    void loadSettings() {
        QSettings settings("ClickLockQt", "ClickLockQt");
        auto setCombo = [](QComboBox *box, int value) { int i = box->findData(value); if (i >= 0) box->setCurrentIndex(i); };
        setCombo(leftMap, settings.value("physical_left", BTN_RIGHT).toInt());
        setCombo(rightMap, settings.value("physical_right", BTN_LEFT).toInt());
        setCombo(lockButton, settings.value("clicklock_button", 0).toInt());
        hold->setValue(settings.value("hold_ms", 1000).toInt());
    }
    bool saveConfig() {
        if (leftMap->currentData().toInt() == rightMap->currentData().toInt()) {
            QMessageBox::warning(this, "Invalid mapping", "The two physical buttons must be assigned different actions."); return false;
        }
        QString path = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/clicklock-qt.conf";
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            QMessageBox::warning(this, "ClickLock Qt", "Cannot write temporary configuration file."); return false;
        }
        QByteArray data;
        data += "physical_left=" + QByteArray::number(leftMap->currentData().toInt()) + "\n";
        data += "physical_right=" + QByteArray::number(rightMap->currentData().toInt()) + "\n";
        data += "clicklock_button=" + QByteArray::number(lockButton->currentData().toInt()) + "\n";
        data += "hold_ms=" + QByteArray::number(hold->value()) + "\n";
        if (file.write(data) != data.size()) { file.close(); QMessageBox::warning(this, "ClickLock Qt", "Could not write configuration."); return false; }
        file.close();
        QSettings settings("ClickLockQt", "ClickLockQt");
        settings.setValue("physical_left", leftMap->currentData().toInt());
        settings.setValue("physical_right", rightMap->currentData().toInt());
        settings.setValue("clicklock_button", lockButton->currentData().toInt());
        settings.setValue("hold_ms", hold->value());
        settings.sync();
        bool ok = runPrivileged({"install", "-m", "0644", path, "/etc/clicklock-qt.conf"});
        QFile::remove(path);
        return ok;
    }
    void setupTray() {
        if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
        tray = new QSystemTrayIcon(QApplication::style()->standardIcon(QStyle::SP_ComputerIcon), this);
        tray->setToolTip("ClickLock Qt");
        auto *menu = new QMenu(this);
        auto *showAction = menu->addAction("Open ClickLock Qt");
        auto *startAction = menu->addAction("Start service");
        auto *stopAction = menu->addAction("Stop service");
        menu->addSeparator();
        auto *quitAction = menu->addAction("Quit");
        connect(showAction, &QAction::triggered, this, [this] { showNormal(); raise(); activateWindow(); });
        connect(startAction, &QAction::triggered, this, [this] { if (saveConfig()) runPrivileged({"systemctl", "start", "clicklock-qt.service"}); refreshStatus(); });
        connect(stopAction, &QAction::triggered, this, [this] { runPrivileged({"systemctl", "stop", "clicklock-qt.service"}); refreshStatus(); });
        connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);
        tray->setContextMenu(menu);
        connect(tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) { showNormal(); raise(); activateWindow(); }
        });
        tray->show();
    }
    void refreshBootStatus() {
        QProcess p; p.start("systemctl", {"is-enabled", "clicklock-qt.service"}); p.waitForFinished(1500);
        bool enabled = QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed() == "enabled";
        updatingBoot = true; boot->setChecked(enabled); updatingBoot = false;
    }
    void closeEvent(QCloseEvent *event) override {
        if (tray && tray->isVisible()) { hide(); event->ignore(); }
        else event->accept();
    }
    void refreshStatus() {
        QProcess p; p.start("systemctl", {"is-active", "clicklock-qt.service"}); p.waitForFinished(1500);
        QString s = QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed();
        if (s == "active") { status->setText("● Service running"); status->setStyleSheet("color: #279b55; font-weight: 600;"); }
        else { status->setText("○ Service stopped (" + (s.isEmpty() ? QString("unknown") : s) + ")"); status->setStyleSheet("color: palette(text);"); }
        if (tray) tray->setToolTip(status->text());
        refreshBootStatus();
    }
};

#include "gui.moc"
int main(int argc, char **argv) { QApplication app(argc, argv); Window w; w.show(); return app.exec(); }
