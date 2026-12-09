/*
This file is part of HyperGram Desktop (based on Telegram Desktop).

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QVector>

namespace HyperGram {

enum class TilingMode : int {
	Single = 0,
	DualSplit = 1,
	TripleGrid = 2,
};

[[nodiscard]] QString TilingModeLabel(TilingMode mode);

struct ConfigData {
	// 1. AI Second Brain
	bool aiEnabled = false;
	QString aiEndpoint = u"https://api.openai.com/v1"_q;
	QString aiApiKey;
	QString aiModel = u"gpt-4o-mini"_q;
	bool aiDailyDigest = true;
	int aiDigestHour = 9;
	bool aiTtsPodcast = false;
	bool aiSemanticSearch = true;
	bool aiTaskExtractor = true;
	int aiDailyBudget = 100;

	// 2. Tiling Cockpit & Clean Feed
	TilingMode tilingMode = TilingMode::Single;
	int splitRatioPercent = 55;
	bool cleanFeedEnabled = false;
	bool hideUnreadCounters = false;
	int dailyChannelLimitMinutes = 45;
	QVector<quint64> pinnedPeerIds;

	// 3. Stealth & Local E2E
	bool ghostRead = false;
	bool ghostTyping = false;
	bool ghostOnline = false;
	bool stripExifOnSend = true;
	bool customE2eEnabled = false;
	QString customE2ePassphraseHint;
	bool panicShortcutEnabled = true;
	bool panicActive = false;

	// 4. Overlay & Terminal HUD
	bool overlayMode = false;
	bool overlayAlwaysOnTop = true;
	int overlayOpacityPercent = 88;
	bool terminalTheme = false;
	bool crtScanlines = false;
	bool vimNavigation = false;

	// 5. Live Co-op Chats
	bool watchPartyEnabled = false;
	bool sharedWhiteboardEnabled = false;
	bool pomodoroEnabled = false;
	int pomodoroWorkMinutes = 25;
	int pomodoroBreakMinutes = 5;
	bool triggerEffectsEnabled = true;

	friend inline bool operator==(
		const ConfigData &,
		const ConfigData &) = default;
};

[[nodiscard]] ConfigData DefaultConfig();

class Manager final {
public:
	[[nodiscard]] static Manager &Instance();

	void load();
	void save() const;

	[[nodiscard]] const ConfigData &data() const;
	[[nodiscard]] rpl::producer<> changes() const;
	[[nodiscard]] rpl::producer<ConfigData> dataValue() const;

	void update(Fn<void(ConfigData&)> mutator);
	void resetToDefaults();

	[[nodiscard]] QString configFilePath() const;
	[[nodiscard]] QByteArray exportJson(bool includeSecrets = false) const;
	[[nodiscard]] bool importJson(const QByteArray &raw);

	[[nodiscard]] int activeCapabilitiesCount() const;
	[[nodiscard]] QString statusSummary() const;

private:
	Manager() = default;

	void ensureLoaded() const;
	void applyLoadedState(ConfigData &&next);

	mutable bool _loaded = false;
	mutable ConfigData _data;
	rpl::event_stream<> _changes;

};

} // namespace HyperGram
