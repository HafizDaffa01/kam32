// Kam32 GUI (C++) — port dari kam32_gui.py
// Build: g++ -std=c++17 -Wall -Wextra -O2 kam32_gui.cpp -o kam32_gui $(pkg-config --cflags --libs Qt6Widgets)
//
// Fitur sama dengan kam32_gui.py (port, connect, s/l/p/c/f/t/h, preview, auto-save ke ./photos/).
// Serial via POSIX termios (tanpa QtSerialPort). DTR/RTS dimatikan saat connect.

#include <QApplication>
#include <QByteArray>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMainWindow>
#include <QMessageBox>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>
#include <QWidget>
#include <QCloseEvent>
#include <QMap>
#include <QPair>

#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <queue>
#include <regex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr int kDefaultBaud = 115200;
const std::vector<int> kFastBauds = {460800, 921600};

struct PhotoMsg {
    int number = 0;
    QString name;
    QByteArray jpeg;
};

enum class CmdKind { Write, Fetch };

struct Cmd {
    CmdKind kind;
    std::string text;
    int number = 0;
};

speed_t to_speed(int baud) {
    switch (baud) {
        case 9600: return B9600;
        case 19200: return B19200;
        case 38400: return B38400;
        case 57600: return B57600;
        case 115200: return B115200;
        case 230400: return B230400;
        case 460800: return B460800;
        case 921600: return B921600;
        default: return B115200;
    }
}

std::string trim_crlf(const std::string &s) {
    size_t end = s.size();
    while (end > 0 && (s[end - 1] == '\n' || s[end - 1] == '\r')) end--;
    return s.substr(0, end);
}

int photo_number_from_name(const std::string &name) {
    std::smatch m;
    static const std::regex re(R"(IMG_(\d+)\.JPG)");
    if (std::regex_search(name, m, re)) return std::stoi(m[1].str());
    return 0;
}

// Custom events (no Q_OBJECT/moc needed)
class LineEvent : public QEvent {
public:
    static QEvent::Type type() {
        static QEvent::Type t = static_cast<QEvent::Type>(QEvent::registerEventType());
        return t;
    }
    explicit LineEvent(QString line) : QEvent(type()), line(std::move(line)) {}
    QString line;
};

class PhotoEvent : public QEvent {
public:
    static QEvent::Type type() {
        static QEvent::Type t = static_cast<QEvent::Type>(QEvent::registerEventType());
        return t;
    }
    explicit PhotoEvent(PhotoMsg msg) : QEvent(type()), msg(std::move(msg)) {}
    PhotoMsg msg;
};

class BaudEvent : public QEvent {
public:
    static QEvent::Type type() {
        static QEvent::Type t = static_cast<QEvent::Type>(QEvent::registerEventType());
        return t;
    }
    explicit BaudEvent(int baud) : QEvent(type()), baud(baud) {}
    int baud;
};

class DisconnectedEvent : public QEvent {
public:
    static QEvent::Type type() {
        static QEvent::Type t = static_cast<QEvent::Type>(QEvent::registerEventType());
        return t;
    }
    DisconnectedEvent() : QEvent(type()) {}
};

} // namespace
class SerialReader {
public:
    explicit SerialReader(QObject *uiTarget) : ui_(uiTarget) {}

    ~SerialReader() { closePort(); }

    bool openPort(const std::string &path, std::string &err) {
        closePort();
        int fd = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (fd < 0) {
            err = std::string("open failed: ") + std::strerror(errno);
            return false;
        }

        // Clear DTR/RTS as early as possible to avoid resetting ESP32-CAM.
        int mctl = 0;
        if (ioctl(fd, TIOCMGET, &mctl) == 0) {
            mctl &= ~(TIOCM_DTR | TIOCM_RTS);
            ioctl(fd, TIOCMSET, &mctl);
        }

        struct termios tio;
        if (tcgetattr(fd, &tio) != 0) {
            err = std::string("tcgetattr failed: ") + std::strerror(errno);
            ::close(fd);
            return false;
        }

        cfmakeraw(&tio);
        tio.c_cflag |= (CLOCAL | CREAD);
        tio.c_cflag &= ~CRTSCTS; // no HW flow control
        tio.c_cflag &= ~HUPCL;   // don't drop DTR on close
        tio.c_cflag &= ~CSTOPB;
        tio.c_cflag &= ~PARENB;
        tio.c_cflag &= ~CSIZE;
        tio.c_cflag |= CS8;

        speed_t sp = to_speed(kDefaultBaud);
        cfsetispeed(&tio, sp);
        cfsetospeed(&tio, sp);

        // Read timeout via VMIN/VTIME (deciseconds).
        tio.c_cc[VMIN] = 0;
        tio.c_cc[VTIME] = 2; // 0.2s

        if (tcsetattr(fd, TCSANOW, &tio) != 0) {
            err = std::string("tcsetattr failed: ") + std::strerror(errno);
            ::close(fd);
            return false;
        }

        // Ensure DTR/RTS still low after tcsetattr.
        if (ioctl(fd, TIOCMGET, &mctl) == 0) {
            mctl &= ~(TIOCM_DTR | TIOCM_RTS);
            ioctl(fd, TIOCMSET, &mctl);
        }

        // Clear non-blocking for simpler blocking+select behavior.
        int flags = fcntl(fd, F_GETFL, 0);
        if (flags >= 0) fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);

        // Apply read timeout via termios (VTIME in deciseconds).
        struct termios tio2;
        if (tcgetattr(fd, &tio2) == 0) {
            tio2.c_cc[VMIN] = 0;
            tio2.c_cc[VTIME] = 2; // 0.2s
            tcsetattr(fd, TCSANOW, &tio2);
        }

        tcflush(fd, TCIOFLUSH);

        fd_ = fd;
        baud_ = kDefaultBaud;
        stop_ = false;

        // Handshake: ensure device responds at 115200. Retry ~5s to cover watchdog-revert window.
        bool synced = false;
        for (int i = 0; i < 10 && !stop_; ++i) {
            writeRaw("SYN\n");
            if (expectToken("SYN-ACK", 500)) {
                synced = true;
                break;
            }
        }
        if (!synced) {
            err = "perangkat tidak menjawab SYN-ACK";
            ::close(fd_);
            fd_ = -1;
            return false;
        }

        thread_ = std::thread(&SerialReader::run, this);
        return true;
    }

    void closePort() {
        stop_ = true;
        int fd = fd_.exchange(-1);
        if (fd >= 0) ::close(fd);
        if (thread_.joinable() && std::this_thread::get_id() != thread_.get_id()) {
            thread_.join();
        } else if (thread_.joinable()) {
            thread_.detach();
        }
    }

    bool isOpen() const { return fd_ >= 0 && !stop_; }

    void send(const std::string &text) {
        std::lock_guard<std::mutex> lk(mu_);
        queue_.push(Cmd{CmdKind::Write, text, 0});
    }

    void fetchPhoto(int number) {
        std::lock_guard<std::mutex> lk(mu_);
        queue_.push(Cmd{CmdKind::Fetch, "", number});
    }

private:
    void postLine(const QString &line) {
        if (ui_) QCoreApplication::postEvent(ui_, new LineEvent(line));
    }
    void postBaud(int baud) {
        if (ui_) QCoreApplication::postEvent(ui_, new BaudEvent(baud));
    }
    void postPhoto(const PhotoMsg &msg) {
        if (ui_) QCoreApplication::postEvent(ui_, new PhotoEvent(msg));
    }

    bool writeRaw(const std::string &text) {
        if (fd_ < 0) return false;
        const char *p = text.data();
        size_t left = text.size();
        while (left > 0) {
            ssize_t n = ::write(fd_, p, left);
            if (n < 0) {
                if (errno == EINTR) continue;
                postLine(QString("[kirim gagal] %1").arg(QString::fromLocal8Bit(std::strerror(errno))));
                return false;
            }
            p += n;
            left -= static_cast<size_t>(n);
        }
        tcdrain(fd_);
        return true;
    }

    // Read bytes until '\n' or timeoutMs expires. Returns true if a line was read.
    bool readLine(std::string &out, int timeoutMs) {
        out.clear();
        if (fd_ < 0) return false;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (!stop_) {
            auto now = std::chrono::steady_clock::now();
            if (now >= deadline) return false;
            auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
            struct timeval tv;
            tv.tv_sec = static_cast<long>(remaining / 1000);
            tv.tv_usec = static_cast<long>((remaining % 1000) * 1000);
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(fd_, &rfds);
            int r = select(fd_ + 1, &rfds, nullptr, nullptr, &tv);
            if (r < 0) {
                if (errno == EINTR) continue;
                return false;
            }
            if (r == 0) continue; // loop until deadline
            char c;
            ssize_t n = ::read(fd_, &c, 1);
            if (n < 0) {
                if (errno == EINTR) continue;
                return false;
            }
            if (n == 0) continue;
            out.push_back(c);
            if (c == '\n') return true;
            // keep reading until newline
        }
        return false;
    }

    bool expectToken(const std::string &token, int timeoutMs) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (!stop_) {
            auto now = std::chrono::steady_clock::now();
            if (now >= deadline) return false;
            auto remaining = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
            if (remaining <= 0) return false;
            std::string line;
            int slice = remaining < 200 ? remaining : 200;
            if (readLine(line, slice)) {
                if (line.find(token) != std::string::npos) return true;
            }
        }
        return false;
    }

    void setBaud(int baud) {
        if (fd_ < 0) return;
        struct termios tio;
        if (tcgetattr(fd_, &tio) != 0) return;
        speed_t sp = to_speed(baud);
        cfsetispeed(&tio, sp);
        cfsetospeed(&tio, sp);
        tcsetattr(fd_, TCSANOW, &tio);
        baud_ = baud;
        postBaud(baud);
    }

    // Returns "ok" | "ack_fail" | "syn_fail" (mirrors Python).
    std::string tryBaud(int rate) {
        writeRaw("BAUD " + std::to_string(rate) + "\n");
        if (!expectToken("BAUD-ACK", 1000)) return "ack_fail";
        setBaud(rate);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        for (int i = 0; i < 3; ++i) {
            writeRaw("SYN\n");
            if (expectToken("SYN-ACK", 500)) return "ok";
        }
        return "syn_fail";
    }

    bool waitSync() {
        setBaud(kDefaultBaud);
        for (int i = 0; i < 30 && !stop_; ++i) {
            writeRaw("SYN\n");
            if (expectToken("SYN-ACK", 100)) return true;
        }
        return false;
    }

    void readDump(int number) {
        (void)number;
        bool collecting = false;
        std::string name;
        std::string b64;
        static const std::regex beginRe(R"(^-----BEGIN (IMG_\d+\.JPG)-----$)");
        static const std::regex endRe(R"(^-----END (IMG_\d+\.JPG)-----$)");

        while (!stop_) {
            std::string raw;
            if (!readLine(raw, 5000)) {
                postLine("[timeout dump]");
                break;
            }
            std::string line = trim_crlf(raw);
            postLine(QString::fromUtf8(line.c_str()));

            if (collecting) {
                std::smatch m;
                if (std::regex_match(line, m, endRe)) {
                    QByteArray jpeg = QByteArray::fromBase64(QByteArray::fromStdString(b64));
                    PhotoMsg msg;
                    msg.number = photo_number_from_name(name);
                    msg.name = QString::fromStdString(name);
                    msg.jpeg = jpeg;
                    postPhoto(msg);
                    return;
                }
                // append stripped content
                std::string s = line;
                // remove spaces
                std::string compact;
                compact.reserve(s.size());
                for (char c : s) {
                    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
                    compact.push_back(c);
                }
                b64 += compact;
                continue;
            }
            std::smatch m;
            if (std::regex_match(line, m, beginRe)) {
                name = m[1].str();
                collecting = true;
                b64.clear();
            }
        }
    }

    void transfer(int number) {
        int working = kDefaultBaud;
        bool synFail = false;
        for (int rate : kFastBauds) {
            std::string r = tryBaud(rate);
            if (r == "ok") {
                working = rate;
                continue;
            }
            if (r == "syn_fail") synFail = true;
            break;
        }
        if (synFail) {
            if (!waitSync()) {
                postLine("[gagal sinkron baud, transfer dibatalkan]");
                return;
            }
            if (working != kDefaultBaud && tryBaud(working) != "ok") {
                waitSync();
                postLine("[gagal naik baud, transfer dibatalkan]");
                return;
            }
        }
        writeRaw("p " + std::to_string(number) + "\n");
        readDump(number);
        if (baud_ != kDefaultBaud) {
            setBaud(kDefaultBaud);
        }
    }

    void run() {
        while (!stop_ && fd_ >= 0) {
            Cmd cmd;
            bool hasCmd = false;
            {
                std::lock_guard<std::mutex> lk(mu_);
                if (!queue_.empty()) {
                    cmd = queue_.front();
                    queue_.pop();
                    hasCmd = true;
                }
            }
            if (hasCmd) {
                if (cmd.kind == CmdKind::Write) {
                    writeRaw(cmd.text);
                } else if (cmd.kind == CmdKind::Fetch) {
                    try {
                        transfer(cmd.number);
                    } catch (...) {
                        postLine("[transfer error]");
                    }
                }
                continue;
            }

            std::string raw;
            if (!readLine(raw, 200)) {
                // timeout is normal; loop again
                // but detect closed fd
                if (fd_ < 0) break;
                continue;
            }
            std::string line = trim_crlf(raw);
            postLine(QString::fromUtf8(line.c_str()));
        }

        if (!stop_) {
            postLine("[terputus]");
            if (ui_) QCoreApplication::postEvent(ui_, new DisconnectedEvent());
        }
    }

    QObject *ui_ = nullptr;
    std::atomic<int> fd_{-1};
    std::atomic<bool> stop_{false};
    std::thread thread_;
    std::mutex mu_;
    std::queue<Cmd> queue_;
    int baud_ = kDefaultBaud;
};

class MainWindow : public QMainWindow {
public:
    MainWindow() {
        setWindowTitle("Kam32 GUI");
        resize(960, 640);

        photoDir_ = QCoreApplication::applicationDirPath() + "/photos";

        auto *central = new QWidget(this);
        setCentralWidget(central);
        auto *root = new QVBoxLayout(central);

        // Connection row
        auto *conn = new QHBoxLayout();
        conn->addWidget(new QLabel("Port:", this));
        portCombo_ = new QComboBox(this);
        portCombo_->setMinimumWidth(220);
        conn->addWidget(portCombo_);
        refreshBtn_ = new QPushButton("Refresh", this);
        conn->addWidget(refreshBtn_);
        connectBtn_ = new QPushButton("Connect", this);
        conn->addWidget(connectBtn_);
        baudLabel_ = new QLabel("Baud: 115200", this);
        conn->addWidget(baudLabel_);
        conn->addStretch(1);
        root->addLayout(conn);

        // Command buttons
        auto *cmds = new QHBoxLayout();
        btnSave_ = new QPushButton("Simpan (s)", this);
        btnList_ = new QPushButton("List (l)", this);
        btnClear_ = new QPushButton("Hapus Semua (c)", this);
        btnFlash_ = new QPushButton("Flash (f)", this);
        btnTheme_ = new QPushButton("Theme (t)", this);
        btnHelp_ = new QPushButton("Help (h)", this);
        cmds->addWidget(btnSave_);
        cmds->addWidget(btnList_);
        cmds->addWidget(btnClear_);
        cmds->addWidget(btnFlash_);
        cmds->addWidget(btnTheme_);
        cmds->addWidget(btnHelp_);
        cmds->addStretch(1);
        root->addLayout(cmds);

        // Splitter
        auto *split = new QSplitter(Qt::Horizontal, this);

        auto *left = new QWidget(this);
        auto *leftL = new QVBoxLayout(left);
        leftL->addWidget(new QLabel("Foto tersimpan (klik untuk ambil):", this));
        photoList_ = new QListWidget(this);
        leftL->addWidget(photoList_);
        saveAsBtn_ = new QPushButton("Simpan sebagai...", this);
        saveAsBtn_->setEnabled(false);
        leftL->addWidget(saveAsBtn_);
        split->addWidget(left);

        auto *right = new QWidget(this);
        auto *rightL = new QVBoxLayout(right);
        previewTitle_ = new QLabel("Belum ada foto dipreview", this);
        previewTitle_->setStyleSheet("font-weight:bold; padding:2px;");
        rightL->addWidget(previewTitle_);
        preview_ = new QLabel("Preview foto", this);
        preview_->setAlignment(Qt::AlignCenter);
        preview_->setMinimumSize(320, 240);
        preview_->setStyleSheet("background:#222; color:#888;");
        rightL->addWidget(preview_, 1);
        log_ = new QPlainTextEdit(this);
        log_->setReadOnly(true);
        log_->setMaximumBlockCount(10000);
        rightL->addWidget(log_, 2);
        split->addWidget(right);

        split->setStretchFactor(0, 1);
        split->setStretchFactor(1, 2);
        root->addWidget(split, 1);

        status_ = new QLabel("Belum terhubung", this);
        root->addWidget(status_);

        // Wiring (no Q_OBJECT/moc; use lambdas)
        QObject::connect(refreshBtn_, &QPushButton::clicked, [this]() { refreshPorts(); });
        QObject::connect(connectBtn_, &QPushButton::clicked, [this]() { toggleConnect(); });

        QObject::connect(btnSave_, &QPushButton::clicked, [this]() { sendCmd("s", true); });
        QObject::connect(btnList_, &QPushButton::clicked, [this]() { sendCmd("l", false); });
        QObject::connect(btnClear_, &QPushButton::clicked, [this]() { sendCmd("c", false); });
        QObject::connect(btnFlash_, &QPushButton::clicked, [this]() { sendCmd("f", true); });
        QObject::connect(btnTheme_, &QPushButton::clicked, [this]() { sendCmd("t", true); });
        QObject::connect(btnHelp_, &QPushButton::clicked, [this]() { sendCmd("h", false); });

        QObject::connect(photoList_, &QListWidget::itemClicked, [this](QListWidgetItem *item) {
            if (!item) return;
            int num = item->data(Qt::UserRole).toInt();
            log(QString("> p %1  (baud cepat)").arg(num));
            if (reader_) reader_->fetchPhoto(num);
        });

        QObject::connect(saveAsBtn_, &QPushButton::clicked, [this]() { saveAs(); });

        reader_ = std::make_unique<SerialReader>(this);
        setConnected(false);
        refreshPorts();
        log("Siap. Pilih port lalu Connect.");
    }

    ~MainWindow() override {
        if (reader_) reader_->closePort();
    }

protected:
    bool event(QEvent *e) override {
        if (e->type() == LineEvent::type()) {
            auto *le = static_cast<LineEvent *>(e);
            onLine(le->line);
            return true;
        }
        if (e->type() == PhotoEvent::type()) {
            auto *pe = static_cast<PhotoEvent *>(e);
            onPhoto(pe->msg);
            return true;
        }
        if (e->type() == BaudEvent::type()) {
            auto *be = static_cast<BaudEvent *>(e);
            baudLabel_->setText(QString("Baud: %1").arg(be->baud));
            return true;
        }
        if (e->type() == DisconnectedEvent::type()) {
            setConnected(false);
            status_->setText("Terputus");
            return true;
        }
        return QMainWindow::event(e);
    }

    void closeEvent(QCloseEvent *ev) override {
        if (reader_) reader_->closePort();
        QMainWindow::closeEvent(ev);
    }

private:
    struct PortInfo {
        QString device;
        QString description;
    };

    static std::vector<PortInfo> listPorts() {
        std::vector<PortInfo> out;
        QDir dev("/dev");
        QStringList patterns = {"ttyUSB*", "ttyACM*"};
        QStringList names = dev.entryList(patterns, QDir::System | QDir::Files, QDir::Name);
        for (const QString &n : names) {
            PortInfo p;
            p.device = "/dev/" + n;
            p.description = n;
            // Try to read a friendly name from sysfs
            QString sysBase = "/sys/class/tty/" + n + "/device";
            // Walk up to find product/manufacturer if present
            QString product;
            QString manufacturer;
            auto readFile = [](const QString &path) -> QString {
                QFile f(path);
                if (!f.open(QIODevice::ReadOnly)) return {};
                return QString::fromUtf8(f.readAll()).trimmed();
            };
            // Common locations
            product = readFile(sysBase + "/../product");
            if (product.isEmpty()) product = readFile(sysBase + "/product");
            manufacturer = readFile(sysBase + "/../manufacturer");
            if (manufacturer.isEmpty()) manufacturer = readFile(sysBase + "/manufacturer");
            if (!product.isEmpty() || !manufacturer.isEmpty()) {
                QString desc = manufacturer.isEmpty() ? product : (manufacturer + " " + product);
                p.description = desc.trimmed();
            } else {
                p.description = "serial";
            }
            out.push_back(p);
        }
        return out;
    }

    static int autoSelect(const std::vector<PortInfo> &ports) {
        auto lower = [](const QString &s) { return s.toLower(); };
        // 1) Real description + common USB-TTL chips
        for (size_t i = 0; i < ports.size(); ++i) {
            QString desc = lower(ports[i].description).trimmed();
            if (desc.isEmpty() || desc == "n/a" || desc == "serial") continue;
            QString blob = desc;
            if (blob.contains("ch340") || blob.contains("cp210") || blob.contains("ftdi") ||
                blob.contains("silicon labs") || blob.contains("usb serial") ||
                blob.contains("usb2.0-serial") || blob.contains("wch")) {
                return static_cast<int>(i);
            }
        }
        // 2) Any real description
        for (size_t i = 0; i < ports.size(); ++i) {
            QString desc = lower(ports[i].description).trimmed();
            if (!desc.isEmpty() && desc != "n/a" && desc != "serial") return static_cast<int>(i);
        }
        // 3) First ttyUSB/ACM
        for (size_t i = 0; i < ports.size(); ++i) {
            if (ports[i].device.contains("ttyUSB") || ports[i].device.contains("ttyACM"))
                return static_cast<int>(i);
        }
        return ports.empty() ? -1 : 0;
    }

    void refreshPorts() {
        portCombo_->clear();
        auto ports = listPorts();
        for (const auto &p : ports) {
            QString label = p.device + " — " + p.description;
            portCombo_->addItem(label, p.device);
        }
        if (ports.empty()) {
            portCombo_->addItem("(tidak ada port)", "");
            return;
        }
        int idx = autoSelect(ports);
        if (idx >= 0 && idx < portCombo_->count()) {
            portCombo_->setCurrentIndex(idx);
            status_->setText(QString("Port otomatis: %1").arg(portCombo_->currentData().toString()));
        }
    }

    void toggleConnect() {
        if (reader_ && reader_->isOpen()) {
            reader_->closePort();
            setConnected(false);
            log("Terputus.");
            return;
        }
        QString device = portCombo_->currentData().toString();
        if (device.isEmpty()) {
            QMessageBox::warning(this, "Kam32", "Tidak ada port dipilih.");
            return;
        }
        std::string err;
        if (!reader_->openPort(device.toStdString(), err)) {
            QMessageBox::critical(this, "Kam32", QString("Gagal buka %1:\n%2").arg(device, QString::fromStdString(err)));
            return;
        }
        setConnected(true);
        log(QString("Terhubung ke %1 (%2 baud).").arg(device).arg(kDefaultBaud));
    }

    void setConnected(bool connected) {
        connectBtn_->setText(connected ? "Disconnect" : "Connect");
        btnSave_->setEnabled(connected);
        btnList_->setEnabled(connected);
        btnClear_->setEnabled(connected);
        btnFlash_->setEnabled(connected);
        btnTheme_->setEnabled(connected);
        btnHelp_->setEnabled(connected);
        portCombo_->setEnabled(!connected);
        refreshBtn_->setEnabled(!connected);
        status_->setText(connected ? "Terhubung" : "Belum terhubung");
        if (!connected) baudLabel_->setText("Baud: 115200");
    }

    void sendCmd(const QString &cmd, bool noNewline) {
        if (!reader_ || !reader_->isOpen()) return;
        std::string payload = cmd.toStdString();
        if (!noNewline) payload += "\n";
        reader_->send(payload);

        if (cmd == "l") {
            photos_.clear();
            photoList_->clear();
            log("> l  (mengambil daftar foto...)");
        } else if (cmd == "c") {
            refreshAfterClear_ = true;
            log("> c  (hapus semua, lalu refresh daftar...)");
        } else if (cmd == "s") {
            refreshAfterSave_ = true;
            log("> s  (simpan foto, lalu refresh daftar...)");
        } else {
            log(QString("> %1").arg(cmd));
        }
    }

    void onLine(const QString &text) {
        static const std::regex listRe(R"(^p\s+(\d+)\s+(IMG_\d+\.JPG)\s+\((\d+)\s+byte\))");
        std::string s = text.toStdString();
        std::smatch m;
        if (std::regex_match(s, m, listRe)) {
            int num = std::stoi(m[1].str());
            QString name = QString::fromStdString(m[2].str());
            int size = std::stoi(m[3].str());
            photos_[num] = qMakePair(name, size);
            rebuildList();
        }

        // After clear completes
        if (refreshAfterClear_ && (text.startsWith("Dihapus") || text == "Storage tidak aktif")) {
            refreshAfterClear_ = false;
            sendCmd("l", false);
        }

        // After save completes
        if (refreshAfterSave_) {
            static const std::regex imgRe(R"(IMG_(\d+)\.JPG)");
            std::smatch im;
            if (text.startsWith("Storage: tersimpan") && std::regex_search(s, im, imgRe)) {
                refreshAfterSave_ = false;
                int num = std::stoi(im[1].str());
                if (reader_) reader_->fetchPhoto(num); // preview
                sendCmd("l", false);                    // refresh list
            } else if (text.startsWith("Storage: tidak aktif") ||
                       text.startsWith("Storage: gagal") ||
                       text.startsWith("Storage: tulis gagal") ||
                       text == "Fail to take a picture!") {
                refreshAfterSave_ = false;
                sendCmd("l", false);
            }
        }

        if (text.startsWith("Film effect:")) {
            status_->setText(text);
        }

        log(text);
    }

    void onPhoto(const PhotoMsg &msg) {
        currentJpeg_ = msg.jpeg;
        currentName_ = msg.name;
        previewTitle_->setText(QString("Preview: %1").arg(currentName_));

        QImage img;
        if (!img.loadFromData(currentJpeg_, "JPG")) {
            preview_->setText("Gagal render JPEG");
            status_->setText(QString("%1: gagal render JPEG").arg(currentName_));
            return;
        }

        QPixmap pix = QPixmap::fromImage(img);
        QPixmap scaled = pix.scaled(preview_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        preview_->setPixmap(scaled);

        // Auto-save to ./photos/
        QDir dir;
        if (!dir.mkpath(photoDir_)) {
            status_->setText(QString("%1: %2 byte — gagal buat folder %3").arg(currentName_).arg(currentJpeg_.size()).arg(photoDir_));
            saveAsBtn_->setEnabled(true);
            return;
        }
        QString path = photoDir_ + "/" + currentName_;
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(currentJpeg_);
            f.close();
            status_->setText(QString("%1: %2 byte — tersimpan ke %3").arg(currentName_).arg(currentJpeg_.size()).arg(path));
        } else {
            status_->setText(QString("%1: %2 byte — gagal simpan: %3").arg(currentName_).arg(currentJpeg_.size()).arg(f.errorString()));
        }
        saveAsBtn_->setEnabled(true);
    }

    void saveAs() {
        if (currentJpeg_.isEmpty()) return;
        QString suggested = currentName_.isEmpty() ? "IMG_00001.JPG" : currentName_;
        QString path = QFileDialog::getSaveFileName(this, "Simpan gambar", suggested, "JPEG (*.jpg *.jpeg)");
        if (path.isEmpty()) return;
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) {
            QMessageBox::critical(this, "Kam32", QString("Gagal simpan:\n%1").arg(f.errorString()));
            return;
        }
        f.write(currentJpeg_);
        f.close();
        status_->setText(QString("Tersimpan ke %1").arg(path));
    }

    void rebuildList() {
        photoList_->clear();
        QList<int> keys = photos_.keys();
        std::sort(keys.begin(), keys.end());
        for (int num : keys) {
            const auto &v = photos_[num];
            auto *item = new QListWidgetItem(QString("IMG_%1.JPG  —  %2 byte").arg(num, 5, 10, QChar('0')).arg(v.second));
            item->setData(Qt::UserRole, num);
            photoList_->addItem(item);
        }
    }

    void log(const QString &text) {
        log_->appendPlainText(text);
    }

    std::unique_ptr<SerialReader> reader_;

    QComboBox *portCombo_ = nullptr;
    QPushButton *refreshBtn_ = nullptr;
    QPushButton *connectBtn_ = nullptr;
    QLabel *baudLabel_ = nullptr;

    QPushButton *btnSave_ = nullptr;
    QPushButton *btnList_ = nullptr;
    QPushButton *btnClear_ = nullptr;
    QPushButton *btnFlash_ = nullptr;
    QPushButton *btnTheme_ = nullptr;
    QPushButton *btnHelp_ = nullptr;

    QListWidget *photoList_ = nullptr;
    QPushButton *saveAsBtn_ = nullptr;
    QLabel *previewTitle_ = nullptr;
    QLabel *preview_ = nullptr;
    QPlainTextEdit *log_ = nullptr;
    QLabel *status_ = nullptr;

    QMap<int, QPair<QString, int>> photos_;
    QByteArray currentJpeg_;
    QString currentName_;
    QString photoDir_;
    bool refreshAfterClear_ = false;
    bool refreshAfterSave_ = false;
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    MainWindow win;
    win.show();
    return app.exec();
}
