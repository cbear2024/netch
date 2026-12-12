#pragma once
#include <QObject>
#include <QProcess>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#ifndef NETCH_NO_QML
#include <QtQml/qqmlregistration.h>
#endif
#include "SubscriptionStore.hpp"
#include "GameLibrary.hpp"
#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <QTemporaryDir>
#include <memory>

class AppController : public QObject {
    Q_OBJECT
#ifndef NETCH_NO_QML
    QML_ELEMENT
    QML_UNCREATABLE("The application owns this controller")
#endif
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool captureActive READ captureActive NOTIFY changed)
    Q_PROPERTY(bool gameStarting READ gameStarting NOTIFY changed)
    Q_PROPERTY(QString captureTraffic READ captureTraffic NOTIFY telemetryChanged)
    Q_PROPERTY(qint64 udpPrioritySent READ udpPrioritySent NOTIFY telemetryChanged)
    Q_PROPERTY(QVariantMap udpProbe READ udpProbe NOTIFY telemetryChanged)
    Q_PROPERTY(QVariantMap liveRates READ liveRates NOTIFY telemetryChanged)
    Q_PROPERTY(QString gameRouteName READ gameRouteName NOTIFY gamesChanged)
    Q_PROPERTY(bool customGameRoute READ hasCustomGameRoute NOTIFY gamesChanged)
    Q_PROPERTY(bool preferGameRoutes READ preferGameRoutes WRITE setPreferGameRoutes NOTIFY changed)
    Q_PROPERTY(bool acceleratePlatforms READ acceleratePlatforms WRITE setAcceleratePlatforms NOTIFY changed)
    Q_PROPERTY(QString corePath READ corePath WRITE setCorePath NOTIFY changed)
    Q_PROPERTY(QString profileName READ profileName NOTIFY changed)
    Q_PROPERTY(QVariantList games READ games NOTIFY gamesChanged)
    Q_PROPERTY(QString selectedGameId READ selectedGameId NOTIFY gamesChanged)
    Q_PROPERTY(QVariantMap selectedGame READ selectedGame NOTIFY gamesChanged)
    Q_PROPERTY(bool gameScanBusy READ gameScanBusy NOTIFY gamesChanged)
    Q_PROPERTY(QString gameStatus READ gameStatus NOTIFY gamesChanged)
    Q_PROPERTY(QVariantList protocols READ protocols CONSTANT)
    Q_PROPERTY(QStringList logs READ logs NOTIFY changed)
    Q_PROPERTY(int legacyModeCount READ legacyModeCount CONSTANT)
    Q_PROPERTY(QVariantList subscriptions READ subscriptions NOTIFY changed)
    Q_PROPERTY(QVariantList nodes READ nodes NOTIFY changed)
    Q_PROPERTY(int nodeCount READ nodeCount NOTIFY changed)
    Q_PROPERTY(QString selectedNodeId READ selectedNodeId NOTIFY changed)
    Q_PROPERTY(QVariantMap selectedNodeMeta READ selectedNodeMeta NOTIFY changed)
    Q_PROPERTY(bool subscriptionBusy READ subscriptionBusy NOTIFY changed)
    Q_PROPERTY(QString subscriptionStatus READ subscriptionStatus NOTIFY changed)
    Q_PROPERTY(bool latencyBusy READ latencyBusy NOTIFY changed)
    Q_PROPERTY(QString latencyStatus READ latencyStatus NOTIFY changed)
    Q_PROPERTY(QString latencyTarget READ latencyTarget WRITE setLatencyTarget NOTIFY changed)
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY changed)
    Q_PROPERTY(QString stunHost READ stunHost WRITE setStunHost NOTIFY changed)
    Q_PROPERTY(QStringList favoriteNodes READ favoriteNodes NOTIFY changed)
    Q_PROPERTY(QVariantList diagnostics READ diagnostics NOTIFY changed)
public:
    explicit AppController(QObject* parent = nullptr, const QString& dataDirectory = {});
    ~AppController() override;
    QString state() const { return state_; }
    QString detail() const { return detail_; }
    bool busy() const { return worker_.state() != QProcess::NotRunning; }
    bool running() const { return state_ == "ready" || captureActive_; }
    bool captureActive() const { return captureActive_; }
    bool gameStarting() const { return gameStarting_; }
    QString captureTraffic() const { return captureTraffic_; }
    qint64 udpPrioritySent() const { return udpPrioritySent_; }
    QVariantMap udpProbe() const { return udpProbe_; }
    QVariantMap liveRates() const;
    int nodeCount() const;
    QString gameRouteName() const;
    bool hasCustomGameRoute() const;
    Q_INVOKABLE void importGameRoute(const QUrl& file);
    Q_INVOKABLE void clearGameRoute();
    bool preferGameRoutes() const { return settings_.value("preferGameRoutes", true).toBool(); }
    void setPreferGameRoutes(bool);
    bool acceleratePlatforms() const { return settings_.value("acceleratePlatforms", true).toBool(); }
    void setAcceleratePlatforms(bool);
    QString corePath() const { return settings_.value("corePath").toString(); }
    void setCorePath(const QString& path);
    QString profileName() const { return profileName_; }
    QVariantList games() const;
    QString selectedGameId() const { return gameLibrary_.selectedId(); }
    QVariantMap selectedGame() const;
    bool gameScanBusy() const { return gameWorker_.state() != QProcess::NotRunning; }
    QString gameStatus() const { return gameStatus_; }
    Q_INVOKABLE void scanGames();
    Q_INVOKABLE void addGame(const QUrl& executable, const QString& name);
    Q_INVOKABLE bool updateGame(const QString& id, const QString& name, const QUrl& executable);
    Q_INVOKABLE void removeGame(const QString& id);
    Q_INVOKABLE void selectGame(const QString& id);
    Q_INVOKABLE bool launchGame();
    QVariantList protocols() const { return protocols_; }
    QStringList logs() const { return logs_; }
    int legacyModeCount() const { return legacyModeCount_; }
    QVariantList subscriptions() const;
    QVariantList nodes() const;
    QString selectedNodeId() const { return store_.selected(); }
    QVariantMap selectedNodeMeta() const;
    bool subscriptionBusy() const { return subscriptionWorker_.state() != QProcess::NotRunning; }
    QString subscriptionStatus() const { return subscriptionStatus_; }
    bool latencyBusy() const { return latencyActive_; }
    QString latencyStatus() const { return latencyStatus_; }
    QString latencyTarget() const { return settings_.value("latencyTarget", "https://www.gstatic.com/generate_204").toString(); }
    void setLatencyTarget(const QString&);
    bool darkMode() const { return settings_.value("darkMode", true).toBool(); }
    void setDarkMode(bool enabled);
    QString stunHost() const { return settings_.value("stunHost", QStringLiteral("stun.cloudflare.com")).toString(); }
    void setStunHost(const QString& host);
    QStringList favoriteNodes() const { return settings_.value("favoriteNodes").toStringList(); }
    Q_INVOKABLE void toggleFavoriteNode(const QString& id);
    QVariantList diagnostics() const { return diagnostics_; }
    Q_INVOKABLE void runDiagnostics();
    Q_INVOKABLE void clearLogs();
    Q_INVOKABLE void testNode(const QString& id);
    Q_INVOKABLE void testNodes(const QStringList& ids);
    Q_INVOKABLE void testAndOptimize(const QStringList& ids);
    Q_INVOKABLE bool selectBestNode(const QStringList& candidateIds = {});
    Q_INVOKABLE void cancelLatencyTests();
    Q_INVOKABLE void addSubscription(const QString& name, const QString& url, const QString& userAgent);
    Q_INVOKABLE void updateSubscription(const QString& id);
    Q_INVOKABLE void removeSubscription(const QString& id);
    Q_INVOKABLE void selectNode(const QString& id);
    Q_INVOKABLE void importProfile(const QUrl&);
    Q_INVOKABLE void importNodeLinks(const QString&);
    Q_INVOKABLE void chooseCore(const QUrl& url) { setCorePath(url.toLocalFile()); }
    Q_INVOKABLE void start();
    Q_INVOKABLE void startGame();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void shutdown();
    Q_INVOKABLE void openLegacy();
signals:
    void changed();
    void telemetryChanged();
    void gamesChanged();
    void actionNotice(const QString& level, const QString& title, const QString& message);
private:
    QVariantMap enrichGame(const QJsonObject& obj, int* extractBudget = nullptr, bool* morePending = nullptr) const;
    QString gameIconCachePath(const QString& id) const;
    void receive();
    void startWorker(const QString& executable, const QString& gameRule = {}, bool includePlatforms = false);
    QString gameRoutePath() const;
    QString customGameRoutePath() const;
    void message(QString state, QString detail);
    void fetchSubscription(QJsonObject request, QString name, QString url, QString userAgent, QString updateId = {});
    void finishSubscription(int exitCode, QProcess::ExitStatus status);
    void refreshProfileName();
    void requestGameTask(QJsonObject);
    void finishGameTask(int, QProcess::ExitStatus);
    void nextLatencyTest();
    void receiveLatency();
    void finishLatencyTest(int, QProcess::ExitStatus);
    void storeLatencyResult(QVariantMap);
    void endLatencyTests();
    QString root_;
    QSettings settings_;
    QString dataDirectory_;
    netch::SubscriptionStore store_;
    netch::GameLibrary gameLibrary_;
    QProcess latencyWorker_;
    QTimer latencyDeadline_, latencyExpiry_;
    std::unique_ptr<QTemporaryDir> latencyDirectory_;
    QHash<QString, QVariantMap> latencyResults_;
    QHash<QString, QVariantList> latencyHistory_;
    QList<QPair<QString, QJsonObject>> latencyQueue_;
    QStringList latencySelectionPool_;
    QByteArray latencyPending_, latencyRequest_, latencyStderr_;
    QJsonObject latencyResult_;
    QString latencyStatus_{QStringLiteral("尚未测试真实连接")}, latencyId_, latencyCore_, latencyBatchTarget_, latencyFailure_;
    int latencyIndex_{}, latencySuccess_{};
    bool latencyActive_{}, latencyCancelled_{}, latencyTimedOut_{}, autoSelectAfterLatency_{};
    QString modeDirectory_, gameStatus_{QStringLiteral("正在准备游戏库")}, gameStoreError_, gameAction_;
    QProcess gameWorker_;
    QTimer gameDeadline_;
    QByteArray gameRequest_, gameOutput_, gameStderr_;
    QProcess subscriptionWorker_;
    QTimer subscriptionDeadline_;
    QByteArray subscriptionOutput_, subscriptionRequest_, subscriptionStderr_;
    QString subscriptionStatus_{QStringLiteral("添加订阅链接，或导入本地订阅文件")};
    QString subscriptionName_, subscriptionUrl_, subscriptionAgent_, subscriptionUpdateId_, storeError_;
    bool manualNodeImport_{};
    QProcess worker_;
    QTimer killTimer_;
    QByteArray pending_, workerStderr_;
    QVariantList protocols_;
    QVariantList diagnostics_;
    QStringList logs_;
    mutable QSet<QString> iconAttempted_;
    mutable bool pendingIconRefresh_{};
    QString state_{"idle"}, detail_{QStringLiteral("导入节点，开始连接")};
    QString profilePath_, profileName_{QStringLiteral("尚未导入节点")};
    int legacyModeCount_{};
    bool quitting_{};
    bool captureActive_{}, gameStarting_{};
    QString captureTraffic_{QStringLiteral("—")};
    qint64 udpPrioritySent_{-1};
    QVariantMap udpProbe_;
    qint64 lastUploadBytes_{}, lastDownloadBytes_{};
    double uploadBps_{}, downloadBps_{}, peakBps_{};
    QVariantList speedHistory_;
    QElapsedTimer statsClock_;
    bool hasStatsSample_{};
};
