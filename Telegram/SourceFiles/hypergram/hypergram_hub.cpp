/*
This file is part of HyperGram Desktop (based on Telegram Desktop).

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "hypergram/hypergram_hub.h"

#include "core/application.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_row.h"
#include "history/history.h"
#include "hypergram/hypergram_settings.h"
#include "lang/lang_keys.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "settings/settings_common_session.h"
#include "storage/storage_domain.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/layers/generic_box.h"
#include "ui/text/text_utilities.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/fields/password_input.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "window/themes/window_theme.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_widgets.h"

#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace Settings {
namespace {

using namespace Builder;

void AddToggle(
		SectionBuilder &builder,
		QString id,
		QString title,
		const style::icon *icon,
		Fn<bool(const HyperGram::ConfigData&)> getter,
		Fn<void(HyperGram::ConfigData&, bool)> setter,
		QStringList keywords = {}) {
	auto &mgr = HyperGram::Manager::Instance();
	auto toggled = mgr.dataValue(
	) | rpl::map([getter](const HyperGram::ConfigData &d) {
		return getter(d);
	});
	const auto button = builder.addButton({
		.id = std::move(id),
		.title = rpl::single(std::move(title)),
		.icon = { icon },
		.toggled = std::move(toggled),
		.keywords = std::move(keywords),
	});
	if (!button) {
		return;
	}
	button->toggledChanges(
	) | rpl::filter([getter](bool checked) {
		return checked != getter(HyperGram::Manager::Instance().data());
	}) | rpl::on_next([setter](bool checked) {
		HyperGram::Manager::Instance().update([&](
				HyperGram::ConfigData &d) {
			setter(d, checked);
		});
	}, button->lifetime());
}

void ShowTilingModeSelector(not_null<Window::SessionController*> controller) {
	static const auto kOptions = std::vector<QString>{
		u"Single (Classic)"_q,
		u"Dual Split (2 Chats)"_q,
		u"Triple Grid (Cockpit)"_q,
	};
	const auto current = int(HyperGram::Manager::Instance().data().tilingMode);
	controller->show(Box(SingleChoiceBox, SingleChoiceBoxArgs{
		.title = rpl::single(u"Cockpit Layout"_q),
		.options = kOptions,
		.initialSelection = std::clamp(current, 0, int(kOptions.size()) - 1),
		.callback = [=](int index) {
			HyperGram::Manager::Instance().update([&](
					HyperGram::ConfigData &d) {
				d.tilingMode = static_cast<HyperGram::TilingMode>(index);
			});
		},
	}));
}

void ShowChannelLimitSelector(
		not_null<Window::SessionController*> controller) {
	static const auto kValues = std::array<int, 5>{ 0, 15, 30, 45, 90 };
	static const auto kOptions = std::vector<QString>{
		u"Unlimited"_q,
		u"15 min / day"_q,
		u"30 min / day"_q,
		u"45 min / day"_q,
		u"90 min / day"_q,
	};
	const auto current = HyperGram::Manager::Instance()
		.data().dailyChannelLimitMinutes;
	auto initial = 3;
	for (auto i = 0; i != int(kValues.size()); ++i) {
		if (kValues[i] == current) {
			initial = i;
			break;
		}
	}
	controller->show(Box(SingleChoiceBox, SingleChoiceBoxArgs{
		.title = rpl::single(u"Daily Channel Time Limit"_q),
		.options = kOptions,
		.initialSelection = initial,
		.callback = [=](int index) {
			const auto minutes = kValues.at(
				std::clamp(index, 0, int(kValues.size()) - 1));
			HyperGram::Manager::Instance().update([&](
					HyperGram::ConfigData &d) {
				d.dailyChannelLimitMinutes = minutes;
			});
		},
	}));
}

void ShowOverlayOpacitySelector(
		not_null<Window::SessionController*> controller) {
	static const auto kValues = std::array<int, 5>{ 60, 75, 85, 92, 100 };
	static const auto kOptions = std::vector<QString>{
		u"60%"_q,
		u"75%"_q,
		u"85%"_q,
		u"92%"_q,
		u"100% (Opaque)"_q,
	};
	const auto current = HyperGram::Manager::Instance()
		.data().overlayOpacityPercent;
	auto initial = 3;
	for (auto i = 0; i != int(kValues.size()); ++i) {
		if (std::abs(kValues[i] - current)
			< std::abs(kValues[initial] - current)) {
			initial = i;
		}
	}
	controller->show(Box(SingleChoiceBox, SingleChoiceBoxArgs{
		.title = rpl::single(u"HUD Overlay Opacity"_q),
		.options = kOptions,
		.initialSelection = initial,
		.callback = [=](int index) {
			const auto percent = kValues.at(
				std::clamp(index, 0, int(kValues.size()) - 1));
			HyperGram::Manager::Instance().update([&](
					HyperGram::ConfigData &d) {
				d.overlayOpacityPercent = percent;
			});
		},
	}));
}

void BuildOverviewSection(SectionBuilder &builder) {
	const auto controller = builder.controller();
	auto &mgr = HyperGram::Manager::Instance();

	builder.addSubsectionTitle(rpl::single(u"Control Center"_q));

	builder.addButton({
		.id = u"hypergram/status"_q,
		.title = rpl::single(u"Active Modules"_q),
		.icon = { &st::menuIconBoosts },
		.label = mgr.dataValue() | rpl::map([](const HyperGram::ConfigData &) {
			return HyperGram::Manager::Instance().statusSummary();
		}),
		.onClick = [controller] {
			HyperGram::ShowCommandPalette(controller);
		},
		.keywords = { u"hypergram"_q, u"status"_q, u"modules"_q },
	});

	builder.addButton({
		.id = u"hypergram/palette"_q,
		.title = rpl::single(u"Command Palette"_q),
		.icon = { &st::menuIconSearch },
		.label = rpl::single(u"Ctrl+Shift+K"_q),
		.onClick = [controller] {
			HyperGram::ShowCommandPalette(controller);
		},
		.keywords = { u"palette"_q, u"commands"_q, u"quick"_q, u"search"_q },
	});

	builder.addButton({
		.id = u"hypergram/panic-now"_q,
		.title = rpl::single(u"Trigger Panic Mode Now"_q),
		.icon = { &st::menuIconLock },
		.label = rpl::single(u"Ctrl+Alt+P"_q),
		.onClick = [controller] {
			HyperGram::TriggerPanicMode(&controller->window());
		},
		.keywords = { u"panic"_q, u"lock"_q, u"emergency"_q, u"hide"_q },
	});

	builder.addDividerText(rpl::single(
		u"Stage 1 Core: all module preferences persist in tdata/hypergram_settings.json and sync across the Hub and Command Palette."_q));
}

void BuildAiSection(SectionBuilder &builder) {
	const auto controller = builder.controller();
	auto &mgr = HyperGram::Manager::Instance();

	builder.addSkip();
	builder.addSubsectionTitle(rpl::single(u"1. AI Second Brain"_q));

	AddToggle(
		builder,
		u"hypergram/ai-enabled"_q,
		u"Enable AI Copilot"_q,
		&st::menuIconEmojiObjects,
		[](const auto &d) { return d.aiEnabled; },
		[](auto &d, bool v) { d.aiEnabled = v; },
		{ u"ai"_q, u"copilot"_q, u"brain"_q });

	builder.addButton({
		.id = u"hypergram/ai-provider"_q,
		.title = rpl::single(u"AI Provider & Model"_q),
		.icon = { &st::menuIconManage },
		.label = mgr.dataValue() | rpl::map([](const HyperGram::ConfigData &d) {
			return d.aiApiKey.isEmpty()
				? (d.aiModel + u" (No key)"_q)
				: d.aiModel;
		}),
		.onClick = [controller] {
			HyperGram::ShowAiConfigBox(controller);
		},
		.keywords = { u"openai"_q, u"api"_q, u"key"_q, u"model"_q, u"endpoint"_q },
	});

	AddToggle(
		builder,
		u"hypergram/ai-digest"_q,
		u"Morning Channel Digest"_q,
		&st::menuIconArticle,
		[](const auto &d) { return d.aiDailyDigest; },
		[](auto &d, bool v) { d.aiDailyDigest = v; },
		{ u"digest"_q, u"summary"_q, u"channels"_q });

	AddToggle(
		builder,
		u"hypergram/ai-tts"_q,
		u"News Audio Podcast (TTS)"_q,
		&st::menuIconUnmute,
		[](const auto &d) { return d.aiTtsPodcast; },
		[](auto &d, bool v) { d.aiTtsPodcast = v; },
		{ u"tts"_q, u"podcast"_q, u"voice"_q, u"audio"_q });

	AddToggle(
		builder,
		u"hypergram/ai-semantic"_q,
		u"Local Semantic Chat Search"_q,
		&st::menuIconSearch,
		[](const auto &d) { return d.aiSemanticSearch; },
		[](auto &d, bool v) { d.aiSemanticSearch = v; },
		{ u"semantic"_q, u"search"_q, u"embeddings"_q });

	AddToggle(
		builder,
		u"hypergram/ai-tasks"_q,
		u"Extract Tasks & Deadlines"_q,
		&st::menuIconCreateTodoList,
		[](const auto &d) { return d.aiTaskExtractor; },
		[](auto &d, bool v) { d.aiTaskExtractor = v; },
		{ u"tasks"_q, u"kanban"_q, u"todo"_q });

	builder.addSkip();
	builder.addDivider();
}

void BuildCockpitSection(SectionBuilder &builder) {
	const auto controller = builder.controller();
	auto &mgr = HyperGram::Manager::Instance();

	builder.addSkip();
	builder.addSubsectionTitle(
		rpl::single(u"2. Tiling Cockpit & Clean Feed"_q));

	builder.addButton({
		.id = u"hypergram/cockpit-layout"_q,
		.title = rpl::single(u"Workspace Tiling Layout"_q),
		.icon = { &st::menuIconShowInFolder },
		.label = mgr.dataValue() | rpl::map([](const HyperGram::ConfigData &d) {
			return HyperGram::TilingModeLabel(d.tilingMode);
		}),
		.onClick = [controller] {
			ShowTilingModeSelector(controller);
		},
		.keywords = { u"tiling"_q, u"split"_q, u"cockpit"_q, u"grid"_q },
	});

	AddToggle(
		builder,
		u"hypergram/clean-feed"_q,
		u"Clean Feed (Anti-Doomscroll)"_q,
		&st::menuIconNews,
		[](const auto &d) { return d.cleanFeedEnabled; },
		[](auto &d, bool v) { d.cleanFeedEnabled = v; },
		{ u"feed"_q, u"rss"_q, u"newspaper"_q, u"doomscroll"_q });

	AddToggle(
		builder,
		u"hypergram/hide-unread"_q,
		u"Hide Unread Counters"_q,
		&st::menuIconMarkRead,
		[](const auto &d) { return d.hideUnreadCounters; },
		[](auto &d, bool v) { d.hideUnreadCounters = v; },
		{ u"unread"_q, u"badges"_q, u"focus"_q });

	builder.addButton({
		.id = u"hypergram/channel-limit"_q,
		.title = rpl::single(u"Daily Channel Time Budget"_q),
		.icon = { &st::menuIconStats },
		.label = mgr.dataValue() | rpl::map([](const HyperGram::ConfigData &d) {
			return d.dailyChannelLimitMinutes > 0
				? u"%1 min"_q.arg(d.dailyChannelLimitMinutes)
				: u"Unlimited"_q;
		}),
		.onClick = [controller] {
			ShowChannelLimitSelector(controller);
		},
		.keywords = { u"limit"_q, u"timer"_q, u"channels"_q },
	});

	builder.addSkip();
	builder.addDivider();
}

void BuildStealthSection(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(
		rpl::single(u"3. Stealth & Local E2E Privacy"_q));

	AddToggle(
		builder,
		u"hypergram/ghost-read"_q,
		u"Ghost Read (Do Not Mark Read)"_q,
		&st::menuIconStealth,
		[](const auto &d) { return d.ghostRead; },
		[](auto &d, bool v) { d.ghostRead = v; },
		{ u"ghost"_q, u"read"_q, u"stealth"_q });

	AddToggle(
		builder,
		u"hypergram/ghost-typing"_q,
		u"Ghost Typing (Hide Typing Status)"_q,
		&st::menuIconStealthLocked,
		[](const auto &d) { return d.ghostTyping; },
		[](auto &d, bool v) { d.ghostTyping = v; },
		{ u"ghost"_q, u"typing"_q, u"stealth"_q });

	AddToggle(
		builder,
		u"hypergram/ghost-online"_q,
		u"Ghost Online (Stay Offline)"_q,
		&st::menuIconStealth,
		[](const auto &d) { return d.ghostOnline; },
		[](auto &d, bool v) { d.ghostOnline = v; },
		{ u"ghost"_q, u"offline"_q, u"online"_q });

	AddToggle(
		builder,
		u"hypergram/strip-exif"_q,
		u"Strip EXIF Metadata on Photo Send"_q,
		&st::menuIconSaveImage,
		[](const auto &d) { return d.stripExifOnSend; },
		[](auto &d, bool v) { d.stripExifOnSend = v; },
		{ u"exif"_q, u"metadata"_q, u"privacy"_q });

	AddToggle(
		builder,
		u"hypergram/custom-e2e"_q,
		u"Local E2E Overlay Encryption"_q,
		&st::menuIcon2SV,
		[](const auto &d) { return d.customE2eEnabled; },
		[](auto &d, bool v) { d.customE2eEnabled = v; },
		{ u"e2e"_q, u"encryption"_q, u"cipher"_q });

	AddToggle(
		builder,
		u"hypergram/panic-shortcut"_q,
		u"Enable Panic Hotkey (Ctrl+Alt+P)"_q,
		&st::menuIconLock,
		[](const auto &d) { return d.panicShortcutEnabled; },
		[](auto &d, bool v) { d.panicShortcutEnabled = v; },
		{ u"panic"_q, u"hotkey"_q, u"lock"_q });

	builder.addSkip();
	builder.addDivider();
}

void BuildHudSection(SectionBuilder &builder) {
	const auto controller = builder.controller();
	auto &mgr = HyperGram::Manager::Instance();

	builder.addSkip();
	builder.addSubsectionTitle(
		rpl::single(u"4. Overlay & Terminal HUD"_q));

	AddToggle(
		builder,
		u"hypergram/overlay-mode"_q,
		u"Floating Gaming / Code Overlay"_q,
		&st::menuIconNewWindow,
		[](const auto &d) { return d.overlayMode; },
		[](auto &d, bool v) { d.overlayMode = v; },
		{ u"overlay"_q, u"hud"_q, u"gaming"_q });

	AddToggle(
		builder,
		u"hypergram/overlay-top"_q,
		u"Keep Overlay Always on Top"_q,
		&st::menuIconPin,
		[](const auto &d) { return d.overlayAlwaysOnTop; },
		[](auto &d, bool v) { d.overlayAlwaysOnTop = v; },
		{ u"topmost"_q, u"pin"_q, u"overlay"_q });

	builder.addButton({
		.id = u"hypergram/overlay-opacity"_q,
		.title = rpl::single(u"Overlay Window Opacity"_q),
		.icon = { &st::menuIconChangeColors },
		.label = mgr.dataValue() | rpl::map([](const HyperGram::ConfigData &d) {
			return u"%1%"_q.arg(d.overlayOpacityPercent);
		}),
		.onClick = [controller] {
			ShowOverlayOpacitySelector(controller);
		},
		.keywords = { u"opacity"_q, u"transparent"_q, u"overlay"_q },
	});

	AddToggle(
		builder,
		u"hypergram/terminal-theme"_q,
		u"Cyber Terminal / TUI Aesthetics"_q,
		&st::menuIconChatBubble,
		[](const auto &d) { return d.terminalTheme; },
		[](auto &d, bool v) { d.terminalTheme = v; },
		{ u"terminal"_q, u"tui"_q, u"cyberpunk"_q });

	AddToggle(
		builder,
		u"hypergram/crt-scanlines"_q,
		u"CRT Scanlines & Phosphor Glow"_q,
		&st::menuIconEmoji,
		[](const auto &d) { return d.crtScanlines; },
		[](auto &d, bool v) { d.crtScanlines = v; },
		{ u"crt"_q, u"retro"_q, u"scanlines"_q });

	AddToggle(
		builder,
		u"hypergram/vim-nav"_q,
		u"Vim Navigation Bindings (j/k/g)"_q,
		&st::menuIconShortcut,
		[](const auto &d) { return d.vimNavigation; },
		[](auto &d, bool v) { d.vimNavigation = v; },
		{ u"vim"_q, u"keyboard"_q, u"navigation"_q });

	builder.addSkip();
	builder.addDivider();
}

void BuildCoopSection(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(rpl::single(u"5. Live Co-op Chats"_q));

	AddToggle(
		builder,
		u"hypergram/coop-watch-party"_q,
		u"Watch Party Sync"_q,
		&st::menuIconShowInChat,
		[](const auto &d) { return d.watchPartyEnabled; },
		[](auto &d, bool v) { d.watchPartyEnabled = v; },
		{ u"watch"_q, u"party"_q, u"video"_q, u"sync"_q });

	AddToggle(
		builder,
		u"hypergram/coop-whiteboard"_q,
		u"Shared Chat Whiteboard"_q,
		&st::menuIconDraw,
		[](const auto &d) { return d.sharedWhiteboardEnabled; },
		[](auto &d, bool v) { d.sharedWhiteboardEnabled = v; },
		{ u"whiteboard"_q, u"draw"_q, u"canvas"_q });

	AddToggle(
		builder,
		u"hypergram/coop-pomodoro"_q,
		u"Co-op Pomodoro Focus Timer"_q,
		&st::menuIconTimer,
		[](const auto &d) { return d.pomodoroEnabled; },
		[](auto &d, bool v) { d.pomodoroEnabled = v; },
		{ u"pomodoro"_q, u"focus"_q, u"timer"_q });

	AddToggle(
		builder,
		u"hypergram/coop-triggers"_q,
		u"Animated Word Trigger Effects"_q,
		&st::menuIconReactions,
		[](const auto &d) { return d.triggerEffectsEnabled; },
		[](auto &d, bool v) { d.triggerEffectsEnabled = v; },
		{ u"effects"_q, u"reactions"_q, u"triggers"_q });

	builder.addSkip();
	builder.addDivider();
}

void BuildConfigToolsSection(SectionBuilder &builder) {
	const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(rpl::single(u"Backup & Config"_q));

	builder.addButton({
		.id = u"hypergram/export-json"_q,
		.title = rpl::single(u"Copy Config JSON to Clipboard"_q),
		.icon = { &st::menuIconCopy },
		.onClick = [controller] {
			const auto json = HyperGram::Manager::Instance().exportJson(false);
			QGuiApplication::clipboard()->setText(QString::fromUtf8(json));
			controller->window().showToast(
				u"HyperGram config copied (API key redacted)."_q);
		},
		.keywords = { u"export"_q, u"json"_q, u"backup"_q, u"clipboard"_q },
	});

	builder.addButton({
		.id = u"hypergram/import-json"_q,
		.title = rpl::single(u"Import Config JSON from Clipboard"_q),
		.icon = { &st::menuIconRestore },
		.onClick = [controller] {
			const auto raw = QGuiApplication::clipboard()->text().toUtf8();
			if (HyperGram::Manager::Instance().importJson(raw)) {
				controller->window().showToast(
					u"HyperGram config imported."_q);
			} else {
				controller->window().showToast(
					u"Clipboard does not contain valid HyperGram JSON."_q);
			}
		},
		.keywords = { u"import"_q, u"json"_q, u"restore"_q },
	});

	builder.addButton({
		.id = u"hypergram/reset-defaults"_q,
		.title = rpl::single(u"Reset HyperGram Settings"_q),
		.icon = { &st::menuIconClear },
		.onClick = [controller] {
			controller->show(Ui::MakeConfirmBox({
				.text = rpl::single(
					u"Reset all HyperGram modules to default settings?"_q),
				.confirmed = [=](Fn<void()> close) {
					HyperGram::Manager::Instance().resetToDefaults();
					close();
					controller->window().showToast(
						u"HyperGram defaults restored."_q);
				},
			}));
		},
		.keywords = { u"reset"_q, u"defaults"_q, u"clear"_q },
	});

	builder.addSkip();
}

class HyperGramHub final : public Section<HyperGramHub> {
public:
	HyperGramHub(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	[[nodiscard]] rpl::producer<QString> title() override;

private:
	void setupContent();

};

const auto kMeta = BuildHelper({
	.id = HyperGramHub::Id(),
	.parentId = MainId(),
	.title = &tr::lng_hypergram_title,
	.icon = &st::menuIconBoosts,
}, [](SectionBuilder &builder) {
	BuildOverviewSection(builder);
	BuildAiSection(builder);
	BuildCockpitSection(builder);
	BuildStealthSection(builder);
	BuildHudSection(builder);
	BuildCoopSection(builder);
	BuildConfigToolsSection(builder);
});

const SectionBuildMethod kHyperGramSection = kMeta.build;

HyperGramHub::HyperGramHub(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

rpl::producer<QString> HyperGramHub::title() {
	return tr::lng_hypergram_title();
}

void HyperGramHub::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kHyperGramSection);
	Ui::ResizeFitChild(this, content);
}

} // namespace

Type HyperGramHubId() {
	return HyperGramHub::Id();
}

} // namespace Settings

namespace HyperGram {
namespace {

struct PaletteEntry {
	QString title;
	QString badge;
	QString keywords;
	not_null<const style::icon*> icon;
	Fn<void()> run;
};

[[nodiscard]] QString OnOff(bool enabled) {
	return enabled ? u"ON"_q : u"OFF"_q;
}

} // namespace

void OpenHub(not_null<Window::SessionController*> controller) {
	controller->showSettings(Settings::HyperGramHubId());
}

void ShowAiConfigBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"AI Second Brain Config"_q));
		box->setWidth(st::boxWideWidth);

		const auto &d = Manager::Instance().data();
		const auto endpoint = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"API Endpoint (OpenAI-compatible)"_q),
			d.aiEndpoint));
		const auto apiKey = box->addRow(object_ptr<Ui::PasswordInput>(
			box,
			st::defaultInputField,
			rpl::single(u"API Key"_q),
			d.aiApiKey));
		const auto model = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Model Name"_q),
			d.aiModel));

		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				u"Saved locally in tdata/hypergram_settings.json. Key stays local and is excluded from clipboard exports."_q,
				st::boxDividerLabel),
			st::boxRowPadding);

		box->setFocusCallback([=] {
			endpoint->setFocusFast();
		});

		box->addButton(tr::lng_settings_save(), [=] {
			const auto ep = endpoint->getLastText().trimmed();
			const auto key = apiKey->getLastText().trimmed();
			const auto mdl = model->getLastText().trimmed();
			Manager::Instance().update([&](ConfigData &cfg) {
				if (!ep.isEmpty()) {
					cfg.aiEndpoint = ep;
				}
				cfg.aiApiKey = key;
				if (!mdl.isEmpty()) {
					cfg.aiModel = mdl;
				}
			});
			box->closeBox();
			controller->window().showToast(u"AI configuration saved."_q);
		});
		box->addButton(tr::lng_cancel(), [=] {
			box->closeBox();
		});
	}));
}

void ShowCommandPalette(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"HyperGram Command Palette"_q));
		box->setWidth(460);
		box->setMaxHeight(520);

		auto searchWrap = object_ptr<Ui::PaddingWrap<Ui::InputField>>(
			box,
			object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(u"Type command, module, or chat name..."_q)),
			QMargins(
				st::boxRowPadding.left(),
				0,
				st::boxRowPadding.right(),
				st::boxRowPadding.bottom()));
		const auto searchPinned = box->setPinnedToTopContent(
			std::move(searchWrap));
		const auto searchField = searchPinned->entity();

		const auto results = box->verticalLayout();
		const auto firstAction = std::make_shared<Fn<void()>>();

		const auto rebuild = [=](const QString &rawQuery) {
			results->clear();
			*firstAction = nullptr;
			const auto query = rawQuery.trimmed();
			const auto &cfg = Manager::Instance().data();

			auto entries = std::vector<PaletteEntry>{
				{
					u"Open HyperGram Control Hub"_q,
					u"Ctrl+Shift+H"_q,
					u"hub settings modules config"_q,
					&st::menuIconBoosts,
					[=] {
						box->closeBox();
						OpenHub(controller);
					},
				},
				{
					u"Toggle AI Second Brain"_q,
					OnOff(cfg.aiEnabled),
					u"ai copilot brain digest summary"_q,
					&st::menuIconEmojiObjects,
					[=] {
						Manager::Instance().update([](ConfigData &d) {
							d.aiEnabled = !d.aiEnabled;
						});
						box->closeBox();
						controller->window().showToast(
							Manager::Instance().data().aiEnabled
								? u"AI Second Brain: ON"_q
								: u"AI Second Brain: OFF"_q);
					},
				},
				{
					u"Configure AI Provider & Key"_q,
					cfg.aiModel,
					u"ai key openai model endpoint"_q,
					&st::menuIconManage,
					[=] {
						box->closeBox();
						ShowAiConfigBox(controller);
					},
				},
				{
					u"Cycle Cockpit Tiling Layout"_q,
					TilingModeLabel(cfg.tilingMode),
					u"tiling split cockpit grid layout"_q,
					&st::menuIconShowInFolder,
					[=] {
						Manager::Instance().update([](ConfigData &d) {
							d.tilingMode = static_cast<TilingMode>(
								(int(d.tilingMode) + 1) % 3);
						});
						box->closeBox();
						controller->window().showToast(
							u"Cockpit Layout: "_q + TilingModeLabel(
								Manager::Instance().data().tilingMode));
					},
				},
				{
					u"Toggle Clean Feed (Anti-Doomscroll)"_q,
					OnOff(cfg.cleanFeedEnabled),
					u"clean feed news rss anti doomscroll"_q,
					&st::menuIconNews,
					[=] {
						Manager::Instance().update([](ConfigData &d) {
							d.cleanFeedEnabled = !d.cleanFeedEnabled;
						});
						box->closeBox();
					},
				},
				{
					u"Toggle Ghost Read (Stealth)"_q,
					OnOff(cfg.ghostRead),
					u"ghost read stealth privacy"_q,
					&st::menuIconStealth,
					[=] {
						Manager::Instance().update([](ConfigData &d) {
							d.ghostRead = !d.ghostRead;
						});
						box->closeBox();
					},
				},
				{
					u"Toggle Ghost Typing (Stealth)"_q,
					OnOff(cfg.ghostTyping),
					u"ghost typing stealth privacy"_q,
					&st::menuIconStealthLocked,
					[=] {
						Manager::Instance().update([](ConfigData &d) {
							d.ghostTyping = !d.ghostTyping;
						});
						box->closeBox();
					},
				},
				{
					u"Toggle Floating HUD Overlay"_q,
					OnOff(cfg.overlayMode),
					u"overlay hud gaming topmost"_q,
					&st::menuIconNewWindow,
					[=] {
						Manager::Instance().update([](ConfigData &d) {
							d.overlayMode = !d.overlayMode;
						});
						box->closeBox();
					},
				},
				{
					u"Toggle Cyber Terminal Mode"_q,
					OnOff(cfg.terminalTheme),
					u"terminal tui crt cyber retro"_q,
					&st::menuIconChatBubble,
					[=] {
						Manager::Instance().update([](ConfigData &d) {
							d.terminalTheme = !d.terminalTheme;
						});
						box->closeBox();
					},
				},
				{
					u"Toggle Watch Party Sync"_q,
					OnOff(cfg.watchPartyEnabled),
					u"coop watch party video sync"_q,
					&st::menuIconShowInChat,
					[=] {
						Manager::Instance().update([](ConfigData &d) {
							d.watchPartyEnabled = !d.watchPartyEnabled;
						});
						box->closeBox();
					},
				},
				{
					u"Toggle Co-op Pomodoro Timer"_q,
					OnOff(cfg.pomodoroEnabled),
					u"pomodoro timer focus coop"_q,
					&st::menuIconTimer,
					[=] {
						Manager::Instance().update([](ConfigData &d) {
							d.pomodoroEnabled = !d.pomodoroEnabled;
						});
						box->closeBox();
					},
				},
				{
					u"Toggle Night Mode"_q,
					OnOff(Window::Theme::IsNightMode()),
					u"theme night dark mode"_q,
					&st::menuIconNightMode,
					[=] {
						box->closeBox();
						Window::Theme::ToggleNightModeWithConfirmation(
							&controller->window(),
							[] {
								Window::Theme::ToggleNightMode();
								Window::Theme::KeepApplied();
							});
					},
				},
				{
					u"Trigger Panic Mode"_q,
					u"Ctrl+Alt+P"_q,
					u"panic lock emergency stealth"_q,
					&st::menuIconLock,
					[=] {
						const auto win = &controller->window();
						box->closeBox();
						TriggerPanicMode(win);
					},
				},
			};

			auto shownCommands = 0;
			Ui::AddSubsectionTitle(results, rpl::single(u"Actions"_q));
			for (const auto &entry : entries) {
				const auto matches = query.isEmpty()
					|| entry.title.contains(query, Qt::CaseInsensitive)
					|| entry.keywords.contains(query, Qt::CaseInsensitive)
					|| entry.badge.contains(query, Qt::CaseInsensitive);
				if (!matches) {
					continue;
				}
				if (!*firstAction) {
					*firstAction = entry.run;
				}
				const auto button = Settings::AddButtonWithLabel(
					results,
					rpl::single(entry.title),
					rpl::single(entry.badge),
					st::settingsButton,
					{ entry.icon });
				button->setClickedCallback(entry.run);
				++shownCommands;
			}

			// Quick chat jump section
			const auto indexed = controller->session().data()
				.chatsList()->indexed();
			auto chatRows = std::vector<not_null<Dialogs::Row*>>();
			if (query.isEmpty()) {
				for (const auto &row : indexed->all()) {
					chatRows.push_back(row);
					if (int(chatRows.size()) >= 6) {
						break;
					}
				}
			} else if (const auto words = Settings::SearchWords(query);
					!words.isEmpty()) {
				chatRows = indexed->filtered(words);
			}

			auto shownChats = 0;
			if (!chatRows.empty()) {
				Ui::AddSkip(results);
				Ui::AddSubsectionTitle(results, rpl::single(u"Jump to Chat"_q));
				for (const auto &row : chatRows) {
					const auto peer = row->key().peer();
					if (!peer) {
						continue;
					}
					const auto openChat = [=] {
						box->closeBox();
						controller->showPeerHistory(peer);
					};
					if (!*firstAction) {
						*firstAction = openChat;
					}
					const auto kind = peer->isChannel()
						? u"Channel"_q
						: peer->isUser()
						? u"DM"_q
						: u"Group"_q;
					const auto button = Settings::AddButtonWithLabel(
						results,
						rpl::single(peer->name()),
						rpl::single(kind),
						st::settingsButton,
						{ &st::menuIconChatBubble });
					button->setClickedCallback(openChat);
					if (++shownChats >= 8) {
						break;
					}
				}
			}

			if (shownCommands == 0 && shownChats == 0) {
				results->add(
					object_ptr<Ui::FlatLabel>(
						results,
						u"No matching commands or chats."_q,
						st::boxDividerLabel),
					st::boxRowPadding);
			}
			results->resizeToWidth(box->width());
		};

		rebuild(QString());

		searchField->changes(
		) | rpl::on_next([=] {
			rebuild(searchField->getLastText());
		}, box->lifetime());

		searchField->submits(
		) | rpl::on_next([=] {
			if (*firstAction) {
				(*firstAction)();
			}
		}, box->lifetime());

		box->setFocusCallback([=] {
			searchField->setFocusFast();
		});
		box->addButton(tr::lng_close(), [=] {
			box->closeBox();
		});
	}));
}

void TriggerPanicMode(Window::Controller *window) {
	const auto &cfg = Manager::Instance().data();
	if (!cfg.panicShortcutEnabled) {
		return;
	}
	Manager::Instance().update([](ConfigData &d) {
		d.panicActive = true;
		d.ghostRead = true;
		d.ghostTyping = true;
		d.ghostOnline = true;
	});
	auto &app = Core::App();
	if (!app.passcodeLocked() && app.domain().local().hasLocalPasscode()) {
		app.maybeLockByPasscode();
		return;
	}
	if (window) {
		window->minimize();
		window->showToast(
			u"HyperGram Panic Mode enabled: stealth active."_q);
	} else {
		app.minimizeActiveWindow();
	}
}

} // namespace HyperGram
