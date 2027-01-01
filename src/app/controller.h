#pragma once
#include "sim.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QPointF>
#include <deque>

// A short visual effect on the map.
struct Burst { QPointF at; double born; bool good; };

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

public:
    explicit Controller(QObject *parent = nullptr);

    net::Sim sim;
    std::vector<Burst> bursts;
    // Dijkstra played step by step
    net::Routes explainRoutes;
    double explainStart = -1;
    double clock() const { return wall_.elapsed() / 1000.0; }

    QVariantMap strings() const;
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

signals:
    void langChanged();
    void paramsChanged();
    void selectionChanged();
    void statsChanged();
    void analysisChanged();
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

    void drain();
    void sample(double span);
    void recompute();
    void restart();
};
