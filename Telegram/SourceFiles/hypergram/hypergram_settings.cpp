/*
This file is part of HyperGram Desktop (based on Telegram Desktop).

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "hypergram/hypergram_settings.h"

#include "settings.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>

namespace HyperGram {
namespace {

constexpr auto kSchemaVersion = 1;

[[nodiscard]] int ClampInt(int value, int minVal, int maxVal) {
	return std::clamp(value, minVal, maxVal);
}

[[nodiscard]] TilingMode ParseTilingMode(int raw) {
	switch (raw) {
	case int(TilingMode::DualSplit): return TilingMode::DualSplit;
	case int(TilingMode::TripleGrid): return TilingMode::TripleGrid;
	default: return TilingMode::Single;
	}
}

[[nodiscard]] QJsonObject SerializeConfig(
		const ConfigData &data,
		bool includeSecrets) {
	auto pinned = QJsonArray();
	for (const auto peerId : data.pinnedPeerIds) {
		pinned.append(QString::number(peerId));
	}

	auto ai = QJsonObject();
	ai.insert(u"enabled"_q, data.aiEnabled);
	ai.insert(u"endpoint"_q, data.aiEndpoint);
	if (includeSecrets && !data.aiApiKey.isEmpty()) {
		ai.insert(u"apiKey"_q, data.aiApiKey);
	}
	ai.insert(u"model"_q, data.aiModel);
	ai.insert(u"dailyDigest"_q, data.aiDailyDigest);
	ai.insert(u"digestHour"_q, data.aiDigestHour);
	ai.insert(u"ttsPodcast"_q, data.aiTtsPodcast);
	ai.insert(u"semanticSearch"_q, data.aiSemanticSearch);
	ai.insert(u"taskExtractor"_q, data.aiTaskExtractor);
	ai.insert(u"dailyBudget"_q, data.aiDailyBudget);

	auto cockpit = QJsonObject();
	cockpit.insert(u"tilingMode"_q, int(data.tilingMode));
	cockpit.insert(u"splitRatioPercent"_q, data.splitRatioPercent);
	cockpit.insert(u"cleanFeedEnabled"_q, data.cleanFeedEnabled);
	cockpit.insert(u"hideUnreadCounters"_q, data.hideUnreadCounters);
	cockpit.insert(
		u"dailyChannelLimitMinutes"_q,
		data.dailyChannelLimitMinutes);
	cockpit.insert(u"pinnedPeerIds"_q, pinned);

	auto stealth = QJsonObject();
	stealth.insert(u"ghostRead"_q, data.ghostRead);
	stealth.insert(u"ghostTyping"_q, data.ghostTyping);
	stealth.insert(u"ghostOnline"_q, data.ghostOnline);
	stealth.insert(u"stripExifOnSend"_q, data.stripExifOnSend);
	stealth.insert(u"customE2eEnabled"_q, data.customE2eEnabled);
	stealth.insert(
		u"customE2ePassphraseHint"_q,
		data.customE2ePassphraseHint);
	stealth.insert(u"panicShortcutEnabled"_q, data.panicShortcutEnabled);
	stealth.insert(u"panicActive"_q, data.panicActive);

	auto hud = QJsonObject();
	hud.insert(u"overlayMode"_q, data.overlayMode);
	hud.insert(u"overlayAlwaysOnTop"_q, data.overlayAlwaysOnTop);
	hud.insert(u"overlayOpacityPercent"_q, data.overlayOpacityPercent);
	hud.insert(u"terminalTheme"_q, data.terminalTheme);
	hud.insert(u"crtScanlines"_q, data.crtScanlines);
	hud.insert(u"vimNavigation"_q, data.vimNavigation);

	auto coop = QJsonObject();
	coop.insert(u"watchPartyEnabled"_q, data.watchPartyEnabled);
	coop.insert(u"sharedWhiteboardEnabled"_q, data.sharedWhiteboardEnabled);
	coop.insert(u"pomodoroEnabled"_q, data.pomodoroEnabled);
	coop.insert(u"pomodoroWorkMinutes"_q, data.pomodoroWorkMinutes);
	coop.insert(u"pomodoroBreakMinutes"_q, data.pomodoroBreakMinutes);
	coop.insert(u"triggerEffectsEnabled"_q, data.triggerEffectsEnabled);

	auto root = QJsonObject();
	root.insert(u"schemaVersion"_q, kSchemaVersion);
	root.insert(u"ai"_q, ai);
	root.insert(u"cockpit"_q, cockpit);
	root.insert(u"stealth"_q, stealth);
	root.insert(u"hud"_q, hud);
	root.insert(u"coop"_q, coop);
	return root;
}

[[nodiscard]] bool DeserializeConfig(
		const QJsonObject &root,
		const ConfigData &fallback,
		ConfigData &out) {
	if (root.isEmpty()) {
		return false;
	}
	out = fallback;

	if (const auto aiVal = root.value(u"ai"_q); aiVal.isObject()) {
		const auto ai = aiVal.toObject();
		out.aiEnabled = ai.value(u"enabled"_q).toBool(out.aiEnabled);
		const auto endpoint = ai.value(u"endpoint"_q).toString().trimmed();
		if (!endpoint.isEmpty()) {
			out.aiEndpoint = endpoint;
		}
		if (ai.contains(u"apiKey"_q)) {
			out.aiApiKey = ai.value(u"apiKey"_q).toString();
		}
		const auto model = ai.value(u"model"_q).toString().trimmed();
		if (!model.isEmpty()) {
			out.aiModel = model;
		}
		out.aiDailyDigest = ai.value(u"dailyDigest"_q).toBool(
			out.aiDailyDigest);
		out.aiDigestHour = ClampInt(
			ai.value(u"digestHour"_q).toInt(out.aiDigestHour),
			0,
			23);
		out.aiTtsPodcast = ai.value(u"ttsPodcast"_q).toBool(out.aiTtsPodcast);
		out.aiSemanticSearch = ai.value(u"semanticSearch"_q).toBool(
			out.aiSemanticSearch);
		out.aiTaskExtractor = ai.value(u"taskExtractor"_q).toBool(
			out.aiTaskExtractor);
		out.aiDailyBudget = ClampInt(
			ai.value(u"dailyBudget"_q).toInt(out.aiDailyBudget),
			1,
			5000);
	}

	if (const auto cockpitVal = root.value(u"cockpit"_q);
			cockpitVal.isObject()) {
		const auto cockpit = cockpitVal.toObject();
		out.tilingMode = ParseTilingMode(
			cockpit.value(u"tilingMode"_q).toInt(int(out.tilingMode)));
		out.splitRatioPercent = ClampInt(
			cockpit.value(u"splitRatioPercent"_q).toInt(
				out.splitRatioPercent),
			25,
			75);
		out.cleanFeedEnabled = cockpit.value(u"cleanFeedEnabled"_q).toBool(
			out.cleanFeedEnabled);
		out.hideUnreadCounters = cockpit.value(u"hideUnreadCounters"_q)
			.toBool(out.hideUnreadCounters);
		out.dailyChannelLimitMinutes = ClampInt(
			cockpit.value(u"dailyChannelLimitMinutes"_q).toInt(
				out.dailyChannelLimitMinutes),
			0,
			480);
		if (const auto arrVal = cockpit.value(u"pinnedPeerIds"_q);
				arrVal.isArray()) {
			out.pinnedPeerIds.clear();
			for (const auto &entry : arrVal.toArray()) {
				bool ok = false;
				const auto id = entry.toString().toULongLong(&ok);
				if (ok && id != 0) {
					out.pinnedPeerIds.push_back(id);
				}
			}
		}
	}

	if (const auto stealthVal = root.value(u"stealth"_q);
			stealthVal.isObject()) {
		const auto stealth = stealthVal.toObject();
		out.ghostRead = stealth.value(u"ghostRead"_q).toBool(out.ghostRead);
		out.ghostTyping = stealth.value(u"ghostTyping"_q).toBool(
			out.ghostTyping);
		out.ghostOnline = stealth.value(u"ghostOnline"_q).toBool(
			out.ghostOnline);
		out.stripExifOnSend = stealth.value(u"stripExifOnSend"_q).toBool(
			out.stripExifOnSend);
		out.customE2eEnabled = stealth.value(u"customE2eEnabled"_q).toBool(
			out.customE2eEnabled);
		out.customE2ePassphraseHint = stealth.value(
			u"customE2ePassphraseHint"_q).toString(
				out.customE2ePassphraseHint);
		out.panicShortcutEnabled = stealth.value(u"panicShortcutEnabled"_q)
			.toBool(out.panicShortcutEnabled);
		out.panicActive = stealth.value(u"panicActive"_q).toBool(
			out.panicActive);
	}

	if (const auto hudVal = root.value(u"hud"_q); hudVal.isObject()) {
		const auto hud = hudVal.toObject();
		out.overlayMode = hud.value(u"overlayMode"_q).toBool(out.overlayMode);
		out.overlayAlwaysOnTop = hud.value(u"overlayAlwaysOnTop"_q).toBool(
			out.overlayAlwaysOnTop);
		out.overlayOpacityPercent = ClampInt(
			hud.value(u"overlayOpacityPercent"_q).toInt(
				out.overlayOpacityPercent),
			40,
			100);
		out.terminalTheme = hud.value(u"terminalTheme"_q).toBool(
			out.terminalTheme);
		out.crtScanlines = hud.value(u"crtScanlines"_q).toBool(
			out.crtScanlines);
		out.vimNavigation = hud.value(u"vimNavigation"_q).toBool(
			out.vimNavigation);
	}

	if (const auto coopVal = root.value(u"coop"_q); coopVal.isObject()) {
		const auto coop = coopVal.toObject();
		out.watchPartyEnabled = coop.value(u"watchPartyEnabled"_q).toBool(
			out.watchPartyEnabled);
		out.sharedWhiteboardEnabled = coop.value(
			u"sharedWhiteboardEnabled"_q).toBool(
				out.sharedWhiteboardEnabled);
		out.pomodoroEnabled = coop.value(u"pomodoroEnabled"_q).toBool(
			out.pomodoroEnabled);
		out.pomodoroWorkMinutes = ClampInt(
			coop.value(u"pomodoroWorkMinutes"_q).toInt(
				out.pomodoroWorkMinutes),
			5,
			120);
		out.pomodoroBreakMinutes = ClampInt(
			coop.value(u"pomodoroBreakMinutes"_q).toInt(
				out.pomodoroBreakMinutes),
			1,
			60);
		out.triggerEffectsEnabled = coop.value(u"triggerEffectsEnabled"_q)
			.toBool(out.triggerEffectsEnabled);
	}

	return true;
}

} // namespace

QString TilingModeLabel(TilingMode mode) {
	switch (mode) {
	case TilingMode::DualSplit: return u"Dual Split"_q;
	case TilingMode::TripleGrid: return u"Triple Grid"_q;
	default: return u"Single"_q;
	}
}

ConfigData DefaultConfig() {
	return ConfigData();
}

Manager &Manager::Instance() {
	static Manager instance;
	return instance;
}

QString Manager::configFilePath() const {
	const auto dir = cWorkingDir();
	if (dir.isEmpty()) {
		return QString();
	}
	return dir + u"tdata/hypergram_settings.json"_q;
}

void Manager::ensureLoaded() const {
	if (_loaded) {
		return;
	}
	const auto path = configFilePath();
	if (path.isEmpty()) {
		return;
	}
	_loaded = true;
	auto file = QFile(path);
	if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
		return;
	}
	auto parseError = QJsonParseError();
	const auto doc = QJsonDocument::fromJson(file.readAll(), &parseError);
	if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
		auto parsed = DefaultConfig();
		if (DeserializeConfig(doc.object(), DefaultConfig(), parsed)) {
			_data = std::move(parsed);
		}
	}
}

void Manager::load() {
	_loaded = false;
	auto next = DefaultConfig();
	const auto path = configFilePath();
	if (!path.isEmpty()) {
		_loaded = true;
		auto file = QFile(path);
		if (file.exists() && file.open(QIODevice::ReadOnly)) {
			auto parseError = QJsonParseError();
			const auto doc = QJsonDocument::fromJson(
				file.readAll(),
				&parseError);
			if (parseError.error == QJsonParseError::NoError
				&& doc.isObject()) {
				DeserializeConfig(doc.object(), DefaultConfig(), next);
			}
		}
	}
	applyLoadedState(std::move(next));
}

void Manager::applyLoadedState(ConfigData &&next) {
	if (_data == next) {
		return;
	}
	_data = std::move(next);
	_changes.fire({});
}

void Manager::save() const {
	ensureLoaded();
	const auto path = configFilePath();
	if (path.isEmpty()) {
		return;
	}
	const auto info = QFileInfo(path);
	QDir().mkpath(info.absolutePath());

	auto file = QSaveFile(path);
	if (!file.open(QIODevice::WriteOnly)) {
		return;
	}
	file.write(exportJson(true));
	file.commit();
}

const ConfigData &Manager::data() const {
	ensureLoaded();
	return _data;
}

rpl::producer<> Manager::changes() const {
	return _changes.events();
}

rpl::producer<ConfigData> Manager::dataValue() const {
	return _changes.events_starting_with(
		{}
	) | rpl::map([=] {
		return data();
	});
}

void Manager::update(Fn<void(ConfigData&)> mutator) {
	ensureLoaded();
	auto next = _data;
	mutator(next);
	if (next == _data) {
		return;
	}
	_data = std::move(next);
	save();
	_changes.fire({});
}

void Manager::resetToDefaults() {
	ensureLoaded();
	auto next = DefaultConfig();
	if (next == _data) {
		return;
	}
	_data = std::move(next);
	save();
	_changes.fire({});
}

QByteArray Manager::exportJson(bool includeSecrets) const {
	ensureLoaded();
	const auto doc = QJsonDocument(SerializeConfig(_data, includeSecrets));
	return doc.toJson(QJsonDocument::Indented);
}

bool Manager::importJson(const QByteArray &raw) {
	ensureLoaded();
	auto parseError = QJsonParseError();
	const auto doc = QJsonDocument::fromJson(raw, &parseError);
	if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
		return false;
	}
	auto parsed = _data;
	if (!DeserializeConfig(doc.object(), _data, parsed)) {
		return false;
	}
	if (parsed != _data) {
		_data = std::move(parsed);
		save();
		_changes.fire({});
	}
	return true;
}

int Manager::activeCapabilitiesCount() const {
	const auto &d = data();
	auto count = 0;
	if (d.aiEnabled) ++count;
	if (d.tilingMode != TilingMode::Single || d.cleanFeedEnabled) ++count;
	if (d.ghostRead || d.ghostTyping || d.ghostOnline || d.customE2eEnabled) {
		++count;
	}
	if (d.overlayMode || d.terminalTheme) ++count;
	if (d.watchPartyEnabled || d.sharedWhiteboardEnabled || d.pomodoroEnabled) {
		++count;
	}
	return count;
}

QString Manager::statusSummary() const {
	const auto &d = data();
	auto active = QStringList();
	if (d.aiEnabled) {
		active.push_back(u"AI"_q);
	}
	if (d.tilingMode != TilingMode::Single || d.cleanFeedEnabled) {
		active.push_back(u"Cockpit"_q);
	}
	if (d.ghostRead || d.ghostTyping || d.ghostOnline || d.customE2eEnabled) {
		active.push_back(u"Stealth"_q);
	}
	if (d.overlayMode || d.terminalTheme) {
		active.push_back(u"HUD"_q);
	}
	if (d.watchPartyEnabled || d.sharedWhiteboardEnabled || d.pomodoroEnabled) {
		active.push_back(u"Co-op"_q);
	}
	if (active.isEmpty()) {
		return u"Core Ready"_q;
	}
	return active.join(u" \u2022 "_q);
}

} // namespace HyperGram
