#include "SubscriptionStore.hpp"
#include "Profile.hpp"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

namespace netch {
QString SubscriptionStore::normalizeSelection(const QJsonArray& groups, const QString& requested) const {
    QString first;
    for (const auto& v : groups) {
        const auto g = v.toObject();
        for (const auto& n : g["nodes"].toArray()) {
            const auto id = g["id"].toString() + "/" + n.toObject()["id"].toString();
            if (first.isEmpty()) first = id;
            if (id == requested) return requested;
        }
    }
    return first;
}
QString SubscriptionStore::load() {
    QFile f(path_);
    if (!f.exists()) return {};
    if (!f.open(QIODevice::ReadOnly) || f.size() > 32 * 1024 * 1024) return QStringLiteral("订阅库读取失败或超过上限");
    QJsonParseError e; const auto d = QJsonDocument::fromJson(f.readAll(), &e).object();
    if (e.error != QJsonParseError::NoError || d["version"].toInt() != 1 || !d["groups"].isArray() || d["groups"].toArray().size() > 32)
        return QStringLiteral("订阅库格式无效，原文件已保留");
    QJsonArray groups;
    for (const auto& v : d["groups"].toArray()) {
        auto g = v.toObject(); QJsonArray nodes;
        if (g["id"].toString().isEmpty() || g["nodes"].toArray().size() > subscriptionNodeLimit) return QStringLiteral("订阅库分组无效");
        for (const auto& n : g["nodes"].toArray()) {
            const auto p = parseProfile(n.toObject(), ProfileUse::Catalog);
            if (!p) continue;
            auto object = profileObject(p.profile); object["id"] = nodeIdentity(object); nodes.append(object);
        }
        g["nodes"] = nodes; groups.append(g);
    }
    groups_ = groups; selected_ = normalizeSelection(groups_, d["selected"].toString()); return {};
}
QJsonObject SubscriptionStore::selectedProfile() const {
    for (const auto& v : groups_) {
        const auto g = v.toObject();
        for (const auto& n : g["nodes"].toArray())
            if (g["id"].toString() + "/" + n.toObject()["id"].toString() == selected_) return n.toObject();
    }
    return {};
}
QString SubscriptionStore::commit(QJsonArray groups, QString selection) {
    selection = normalizeSelection(groups, selection);
    const auto data = QJsonDocument(QJsonObject{{"version", 1}, {"groups", groups}, {"selected", selection}}).toJson(QJsonDocument::Compact);
    if (data.size() > 32 * 1024 * 1024) return QStringLiteral("订阅库超过 32 MiB 上限");
    if (!QDir().mkpath(QFileInfo(path_).absolutePath())) return QStringLiteral("无法创建订阅目录");
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) return QStringLiteral("无法写入订阅库");
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (file.write(data) != data.size() || !file.commit()) return QStringLiteral("订阅库保存失败，原数据已保留");
    groups_ = std::move(groups); selected_ = std::move(selection); return {};
}
QString SubscriptionStore::add(QString name, QString url, QString userAgent, const SubscriptionResult& r, bool manual) {
    if (!r) return r.error.isEmpty() ? QStringLiteral("没有可保存的节点") : r.error;
    if (groups_.size() >= 32) return QStringLiteral("最多保存 32 个订阅或本地分组");
    for (const auto& g : groups_)
        if (!url.isEmpty() && g.toObject()["url"].toString() == url) return QStringLiteral("该订阅已存在，请更新原订阅");
    if (name.trimmed().isEmpty()) name = r.metadata["title"].toString(QStringLiteral("新订阅"));
    auto groups = groups_;
    groups.append(QJsonObject{{"id", QUuid::createUuid().toString(QUuid::WithoutBraces)}, {"name", name.trimmed().left(128)},
        {"url", url}, {"userAgent", userAgent}, {"nodes", r.nodes}, {"metadata", r.metadata},
        {"updated", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}, {"manual", manual}});
    return commit(groups, selected_);
}
QString SubscriptionStore::appendManual(const SubscriptionResult& result, qsizetype& added) {
    added = 0;
    if (!result) return result.error.isEmpty() ? QStringLiteral("没有可导入的节点") : result.error;
    const SubscriptionResult manual{result.nodes, {}, {}, result.skipped};
    auto groups = groups_;
    for (qsizetype i = 0; i < groups.size(); ++i) {
        auto group = groups[i].toObject();
        if (!group["manual"].toBool() || !group["url"].toString().isEmpty()) continue;
        auto nodes = group["nodes"].toArray();
        QSet<QString> seen;
        for (const auto& node : nodes) seen.insert(node.toObject()["id"].toString());
        qsizetype count = 0;
        for (const auto& node : result.nodes) {
            const auto id = node.toObject()["id"].toString();
            if (seen.contains(id)) continue;
            seen.insert(id);
            nodes.append(node);
            ++count;
        }
        if (nodes.size() > subscriptionNodeLimit) return QStringLiteral("手动节点分组已达 512 个节点上限");
        if (!count) return {};
        group["nodes"] = nodes;
        group["updated"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        groups[i] = group;
        const auto error = commit(groups, selected_);
        if (error.isEmpty()) added = count;
        return error;
    }
    const auto error = add(QStringLiteral("手动节点"), {}, {}, manual, true);
    if (error.isEmpty()) added = result.nodes.size();
    return error;
}
QString SubscriptionStore::replace(const QString& id, const SubscriptionResult& r) {
    if (!r) return r.error.isEmpty() ? QStringLiteral("没有可保存的节点") : r.error;
    auto groups = groups_;
    for (qsizetype i = 0; i < groups.size(); ++i) {
        auto g = groups[i].toObject(); if (g["id"].toString() != id) continue;
        g["nodes"] = r.nodes; g["metadata"] = r.metadata; g["updated"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        groups[i] = g;
        auto selection = selected_;
        // Keep the selected endpoint across reordering/renaming. If it vanished,
        // choose within its group before falling back to the first other group.
        if (selection.startsWith(id + "/") && normalizeSelection(QJsonArray{g}, selection) != selection)
            selection = normalizeSelection(QJsonArray{g}, {});
        return commit(groups, selection);
    }
    return QStringLiteral("订阅不存在");
}
QString SubscriptionStore::remove(const QString& id) {
    auto groups = groups_;
    for (qsizetype i = 0; i < groups.size(); ++i)
        if (groups[i].toObject()["id"].toString() == id) { groups.removeAt(i); return commit(groups, selected_); }
    return QStringLiteral("订阅不存在");
}
QString SubscriptionStore::select(const QString& id) {
    if (normalizeSelection(groups_, id) != id || id.isEmpty()) return QStringLiteral("节点不存在");
    return commit(groups_, id);
}
}
