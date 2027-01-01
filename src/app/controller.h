#pragma once
#include "sim.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QPointF>
#include <deque>

// A device lights up when something happens to it.
enum class Flash { Delivered, Passed, Lost };
struct Glow { Flash kind; double born; };

// A running ping or traceroute typed into the console.
struct Job {
    int from = 0, to = 0, seq = 0, count = 4, waiting = 0, got = 0;
    bool trace = false, active = false;
    double nextAt = 0, best = 1e9, worst = 0, sum = 0;
};

class Controller : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap s READ strings NOTIFY langChanged)
    Q_PROPERTY(int lang MEMBER lang_ WRITE setLang NOTIFY langChanged)
    Q_PROPERTY(int src MEMBER src_ NOTIFY paramsChanged)
    Q_PROPERTY(int dst MEMBER dst_ NOTIFY paramsChanged)
    Q_PROPERTY(int mode MEMBER mode_ NOTIFY paramsChanged)
    Q_PROPERTY(int message MEMBER message_ NOTIFY paramsChanged)
    Q_PROPERTY(int mtu MEMBER mtu_ NOTIFY paramsChanged)
    Q_PROPERTY(int window MEMBER window_ NOTIFY paramsChanged)
    Q_PROPERTY(int errors READ errors WRITE setErrors NOTIFY paramsChanged)
    Q_PROPERTY(int metric READ metric WRITE setMetric NOTIFY paramsChanged)
    Q_PROPERTY(double speed MEMBER speed_ NOTIFY paramsChanged)
    Q_PROPERTY(bool paused MEMBER paused_ NOTIFY paramsChanged)
    Q_PROPERTY(bool traffic MEMBER traffic_ NOTIFY paramsChanged)
    Q_PROPERTY(bool chaos MEMBER chaos_ NOTIFY paramsChanged)
    Q_PROPERTY(QString tool MEMBER tool_ NOTIFY paramsChanged)
    Q_PROPERTY(int selectedNode READ selectedNode NOTIFY selectionChanged)
    Q_PROPERTY(int selectedLink READ selectedLink NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap linkInfo READ linkInfo NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList table READ table NOTIFY statsChanged)
    Q_PROPERTY(QStringList log READ log NOTIFY statsChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY statsChanged)
    Q_PROPERTY(QVariantMap live READ live NOTIFY statsChanged)
    Q_PROPERTY(QVariantMap analysis READ analysis NOTIFY analysisChanged)
    Q_PROPERTY(QVariantMap counters READ counters NOTIFY statsChanged)
    Q_PROPERTY(int protocol READ protocol WRITE setProtocol NOTIFY paramsChanged)
    Q_PROPERTY(bool zones MEMBER zones_ NOTIFY paramsChanged)
    Q_PROPERTY(bool addresses MEMBER addresses_ NOTIFY paramsChanged)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(int srcIndex READ srcIndex WRITE setSrcIndex NOTIFY paramsChanged)
    Q_PROPERTY(int dstIndex READ dstIndex WRITE setDstIndex NOTIFY paramsChanged)
    Q_PROPERTY(QStringList console READ console NOTIFY consoleChanged)
    Q_PROPERTY(QString prompt READ prompt NOTIFY consoleChanged)
    Q_PROPERTY(QVariantMap packet READ packet NOTIFY packetChanged)
    Q_PROPERTY(QVariantMap compare READ compareData NOTIFY compareChanged)

public:
    explicit Controller(QObject *parent = nullptr);

    net::Sim sim;
    std::map<int, Glow> glows;
    int inspected() const { return packet_.value("uid").toInt(); }
    bool zones() const { return zones_; }
    bool addresses() const { return addresses_; }
    // Dijkstra played step by step
    net::Routes explainRoutes;
    double explainStart = -1;
    double clock() const { return wall_.elapsed() / 1000.0; }

    QVariantMap strings() const;
    int protocol() const { return int(sim.protocol()); }
    void setProtocol(int p);
    QVariantList devices() const;
    int srcIndex() const { return indexOf(src_); }
    int dstIndex() const { return indexOf(dst_); }
    void setSrcIndex(int i);
    void setDstIndex(int i);
    QStringList console() const { return console_; }
    QString prompt() const;
    QVariantMap packet() const { return packet_; }
    QVariantMap compareData() const { return compare_; }
    void inspect(int uid);
    Q_INVOKABLE void closePacket();
    Q_INVOKABLE void command(const QString &line);
    Q_INVOKABLE void runCompare();
    int errors() const { return sim.errorPercent; }
    int metric() const { return int(sim.metric); }
    int selectedNode() const { return selNode_; }
    int selectedLink() const { return selLink_; }
    int srcNode() const { return src_; }
    int dstNode() const { return dst_; }
    QString toolName() const { return tool_; }
    std::vector<int> highlightPath();
    QVariantMap linkInfo() const;
    QVariantList table();
    QStringList log() const { return log_; }
    QVariantList history() const { return history_; }
    QVariantMap live() const { return live_; }
    QVariantMap analysis() const { return analysis_; }
    QVariantMap counters() const;

    void setLang(int l);
    void setErrors(int e);
    void setMetric(int m);
    void select(int node, int link);
    void edited();   // the topology was changed by hand

    Q_INVOKABLE void send();
    Q_INVOKABLE void step();   // while paused: move a few milliseconds on
    Q_INVOKABLE void generate(int regions, int perRegion);
    Q_INVOKABLE void relearn();
    Q_INVOKABLE void explain();
    Q_INVOKABLE void repair();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setLinkWeight(int weight);
    Q_INVOKABLE void setLinkHalf(bool half);
    Q_INVOKABLE void save();
    Q_INVOKABLE void open();
    Q_INVOKABLE void exportCsv();
    void tick(double ms);
    void advance(double dt);

signals:
    void langChanged();
    void paramsChanged();
    void selectionChanged();
    void statsChanged();
    void analysisChanged();
    void devicesChanged();
    void consoleChanged();
    void packetChanged();
    void compareChanged();
    void frame();
    void topologyReset();

private:
    QTimer timer_, analysisTimer_;
    QElapsedTimer wall_;
    qint64 lastMs_ = 0;
    std::mt19937 rng_{qEnvironmentVariableIsSet("SIM_SEED") ? unsigned(qEnvironmentVariableIntValue("SIM_SEED")) : std::random_device{}()};
    int lang_ = 1, src_ = 1, dst_ = 15, mode_ = 1, message_ = 4000, mtu_ = 250, window_ = 4;
    double speed_ = 0.6;
    bool paused_ = false, traffic_ = false, chaos_ = false;
    QString tool_ = "select";
    int selNode_ = 0, selLink_ = 0;
    QStringList log_;
    QVariantList history_;
    QVariantMap live_, analysis_;
    double sampleClock_ = 0, trafficClock_ = 0, chaosClock_ = 0, uiClock_ = 0;
    std::deque<double> useful_, overhead_, delay_, okRate_, lostRate_;

    bool zones_ = true, addresses_ = false;
    QStringList console_;
    QVariantMap packet_, compare_;
    Job job_;
    std::vector<int> order() const;
    int indexOf(int id) const;
    int consoleDevice() const;
    void print(const QString &line);
    void runJob();
    void jobEvent(const net::Event &e);
    QString nameOf(int id) const { return QString::fromStdString(sim.net.name(id)); }
    QString ipOf(int id) const { return QString::fromStdString(sim.net.ip(id)); }
    void drain();
    void sample(double span);
    void recompute();
    void restart();
};
