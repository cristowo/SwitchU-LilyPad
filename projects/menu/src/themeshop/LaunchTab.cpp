#include "ThemeShopTabBuilders.hpp"
#include "settings/ShellRows.hpp"
#include "settings/tabs/TabBuilders.hpp"
#include "widgets/FolderStyleDraw.hpp"
#include "widgets/LaunchAnimation.hpp"
#include "widgets/ThemeTone.hpp"

#include <nxui/core/I18n.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace {
using Sample = ThemeShopScreen::LaunchSample;
using Motions = std::array<LaunchSet, kLaunchKinds>;

constexpr LaunchKind kOrder[] = {LaunchKind::Flat, LaunchKind::Card, LaunchKind::Box, LaunchKind::Disc}; // the groups
constexpr float kBefore = 0.7f, kAfter = 0.35f; // HOME as it is, and the black
constexpr float kSoon = 0.35f; // of kBefore, when it has just been chosen

// What the picture shows, over and over: a game of that kind on HOME, and how it goes.
struct Play {
    LaunchKind kind = LaunchKind::Flat;
    LaunchMotion motion = LaunchMotion::Middle, out = LaunchMotion::Fall;
    LaunchClose close = LaunchClose::Circle;
    bool shown = false; // its background is on HOME
    bool operator==(const Play&) const = default;
};

// The one of its turn, of those that are ticked.
Play playOf(LaunchKind kind, const Motions& motions, int turn) {
    Play play{.kind = kind};
    const LaunchSet set = motions[static_cast<std::size_t>(kind)];
    const int usual = std::popcount(static_cast<unsigned>(set & everyLaunch(kind)));
    const int logos = std::popcount(static_cast<unsigned>(set & kLogoLaunches)), at = turn % std::max(1, usual + logos);
    play.shown = at >= usual && logos;
    play.motion = pickLaunchMotion(kind, set, LaunchMotion::Random, play.shown ? LaunchScene::Shown : LaunchScene::Hidden,
                                   static_cast<std::uint64_t>(play.shown ? at - usual : at) * 2 + 1); // (odd: with the logo)
    return play;
}

// What the game wears there: what the player chose for the row, if it is of that kind.
RowShape shapeOf(LaunchKind kind, RowShape row, bool cover) {
    if (kind == LaunchKind::Flat) return row == RowShape::Tall && cover ? row : RowShape::Square;
    if (isShell(row) && row != RowShape::Mixed && launchKindOf(row) == kind
        && (cover || artShapeOf(row) != RowShape::Tall)) return row;
    return kind == LaunchKind::Disc ? RowShape::Disc : kind == LaunchKind::Card ? RowShape::Cartridge
        : cover ? RowShape::Case : RowShape::CaseSquare;
}

nxui::Rect around(float x, float y, float w, float h) { return {x - w * 0.5f, y - h * 0.5f, w, h}; }

// A flat cover, as HOME draws it.
void drawFlat(nxui::Renderer& ren, const nxui::Rect& body, float turn, float opacity, const nxui::Texture* art,
              const nxui::Theme& theme) {
    const float radius = 24.f * std::min(1.f, body.width / 200.f);
    const bool turned = std::abs(turn) > 0.002f;
    if (turned) {
        ren.beginTilt({body.center(), {turn, 0.f}});
        GlossyIcon::drawShellSides(ren, RowShape::Square, body, radius, 10.f, theme.panelBase.withAlpha(1.f));
    }
    ren.drawRoundedRect(body, theme.panelBase.withAlpha(opacity), radius);
    if (art) ren.drawTextureRounded(art, body.shrunk(8.f), radius - 4.f, nxui::Color::white().withAlpha(opacity));
    if (turned) ren.endTilt();
}

} // namespace

ThemeShopScreen::Tab themeshop::tabs::LaunchTab::build(ThemeShopScreen& screen) {
    using Tab = ThemeShopScreen::Tab;
    using SettingItem = ThemeShopScreen::SettingItem;
    using ItemType = ThemeShopScreen::ItemType;
    auto& i18n = nxui::I18n::instance();

    Tab t;
    t.name = i18n.tr("launch.section", "When a game starts");
    t.glyph = ThemeShopScreen::TabGlyph::Launch;
    t.items.push_back(Tab::groupsRow({i18n.tr("launch.flat", "Flat"), i18n.tr("launch.cards", "Cartridges"),
                                      i18n.tr("launch.boxes", "Boxes"), i18n.tr("launch.discs", "Discs")}));

    // A row of boxes: those that are ticked take turns, and there is always one (`atLeast`).
    const auto addChoice = [&](int group, std::string label, std::string description, std::vector<std::string> names,
                               int ticked, bool atLeast, std::function<void(int)> choose) {
        SettingItem it;
        it.type = ItemType::Toggle;
        it.group = group;
        it.label = std::move(label);
        it.description = std::move(description);
        it.options = std::move(names);
        it.checkGlyphs.resize(it.options.size()); // (only their names)
        it.intVal = ticked;
        it.onChange = [choose = std::move(choose), atLeast, &screen](SettingItem& self) {
            if (self.intVal == 0 && atLeast) {
                self.intVal = 1 << self.actionButtonFocus;
                screen.requestToast(nxui::I18n::instance().tr("launch.one", "One has to stay ticked."));
                return;
            }
            choose(self.intVal);
            if (screen.m_launchCb) screen.m_launchCb();
        };
        t.items.push_back(std::move(it));
        return t.items.size() - 1;
    };
    const auto nameOf = [&i18n](LaunchKind kind, LaunchMotion motion) {
        switch (motion) {
        case LaunchMotion::Fall:     return i18n.tr("launch.fall", "Spins and falls");
        case LaunchMotion::Click:    return i18n.tr("launch.spin_click", "Spins and clicks in");
        case LaunchMotion::Open:     return i18n.tr("launch.open", "Opens, and its contents come out");
        case LaunchMotion::Enter:    return i18n.tr("launch.enter", "Into the box");
        case LaunchMotion::Roll:     return i18n.tr("launch.roll", "Rolls away");
        case LaunchMotion::Hole:     return i18n.tr("launch.hole", "Through its hole");
        case LaunchMotion::Scene:    return i18n.tr("launch.scene", "Into its background");
        case LaunchMotion::Apart:    return i18n.tr("launch.apart", "The others move away");
        case LaunchMotion::Flip:     return i18n.tr("launch.flip", "Turns over");
        case LaunchMotion::Logo:     return i18n.tr("launch.logo", "Logo to the middle");
        case LaunchMotion::LogoDark: return i18n.tr("launch.logo_dark", "Only the logo");
        case LaunchMotion::Into:     return i18n.tr("launch.into", "Jumps into it");
        case LaunchMotion::Random:
        case LaunchMotion::Middle:   break;
        }
        return kind == LaunchKind::Card ? i18n.tr("launch.click", "To the middle and clicks in")
            : kind == LaunchKind::Disc ? i18n.tr("launch.spin", "Spins in the middle") : i18n.tr("launch.zoom", "Zoom");
    };
    const auto addMotions = [&](int group, std::span<const LaunchMotion> all, std::string label, std::string description) {
        const LaunchKind kind = kOrder[group];
        const auto index = static_cast<std::size_t>(kind);
        std::vector<std::string> names;
        int ticked = 0;
        for (std::size_t i = 0; i < all.size(); ++i) {
            names.push_back(nameOf(kind, all[i]));
            if (screen.m_launchMotions[index] & launchBit(all[i])) ticked |= 1 << i;
        }
        return addChoice(group, std::move(label), std::move(description), std::move(names), ticked,
                         launchBits(all) != kLogoLaunches, [&screen, index, all](int boxes) {
            LaunchSet& set = screen.m_launchMotions[index];
            set &= static_cast<LaunchSet>(~launchBits(all));
            for (std::size_t i = 0; i < all.size(); ++i)
                if (boxes >> i & 1) set |= launchBit(all[i]);
        });
    };
    struct Rows { std::size_t usual, logos, close; }; // (close 0: none)
    std::array<Rows, kLaunchKinds> rows{};
    const std::string turns = i18n.tr("launch.turns", "Tick several and they take turns.");
    for (int group = 0; group < kLaunchKinds; ++group) {
        const LaunchKind kind = kOrder[group];
        Rows& mine = rows[static_cast<std::size_t>(group)];
        mine.usual = addMotions(group, launchMotionsOf(kind), i18n.tr("launch.motions", "Animations"),
            kind == LaunchKind::Flat ? i18n.tr("launch.flat_desc", "Icons and flat covers. Tick several and they take turns.")
            : kind == LaunchKind::Box ? i18n.tr("launch.boxes_desc",
                  "What is inside does what you chose in Cartridges or Discs. Which one it has: [[X]] on the game, Artwork.")
            : turns);
        mine.logos = addMotions(group, kLogoMotions, i18n.tr("launch.shown", "With its background already on HOME"),
            i18n.tr("launch.shown_desc", "Then it is one of these or one of those above, as often."));
        if (kind == LaunchKind::Flat) continue;
        // (one choice for the three of them; both: Random)
        mine.close = addChoice(group, i18n.tr("launch.close", "How the screen closes"),
            i18n.tr("launch.close_desc", "For cartridges, boxes and discs. \"Into the box\" and \"Through its hole\" have their own."),
            {i18n.tr("launch.circle", "In a circle"), i18n.tr("launch.fade", "Fading")}, 0, true,
            [&screen](int boxes) {
                screen.m_launchClose = boxes == 3 ? LaunchClose::Random : boxes == 2 ? LaunchClose::Fade : LaunchClose::Circle;
            });
    }

    struct Player {
        LaunchAnimation anim;
        Play now;
        const Sample* game = nullptr; // null: not read yet
        float at = 0.f;               // since it began, HOME still before it goes
        float seen = 0.f;             // for how long the picture has been there
        float time = 0.f;             // (TabbedOverlayScreen::uiTime)
        int turn = 0;
        float length() const { return kBefore + launchTimes(now.motion, now.out, now.kind).total + kAfter; }
    };
    auto player = std::make_shared<Player>();

    t.onUpdate = [&screen, player, rows](Tab& tab, TabbedOverlayScreen& on) {
        const bool portrait = screen.m_homeStrip.portrait;
        tab.pictureHeight = portrait ? 400.f : 216.f;
        for (const Rows& of : rows) {
            for (const std::size_t i : {of.usual, of.logos, of.close}) {
                if (i == 0) continue;
                SettingItem& row = tab.items[i];
                row.checkColumns = i == of.close || portrait ? 2 : 3;
                row.extraHeight = 54.f * static_cast<float>(row.linesOfChecks());
            }
            if (of.close)
                tab.items[of.close].intVal = screen.m_launchClose == LaunchClose::Random ? 3
                    : screen.m_launchClose == LaunchClose::Fade ? 2 : 1;
        }

        Player& p = *player;
        const float passed = on.uiTime() - std::exchange(p.time, on.uiTime());
        p.game = screen.m_launchSampleCb ? screen.m_launchSampleCb() : nullptr;
        if (!p.game || passed < 0.f || passed > 0.5f) { // it has just been opened
            p.at = p.seen = 0.f;
            p.turn = 0;
        } else {
            p.at += passed;
            p.seen += passed;
        }
        if (p.at >= p.length()) {
            p.at = 0.f;
            ++p.turn;
        }
        // The box that is focused, ticked or not; on anything else, those that are ticked.
        const LaunchKind kind = kOrder[std::clamp(tab.group, 0, kLaunchKinds - 1)];
        const Rows& of = rows[static_cast<std::size_t>(std::clamp(tab.group, 0, kLaunchKinds - 1))];
        const auto boxOf = [&tab](std::size_t row) {
            return row && tab.items[row].contentFocused
                ? std::clamp(tab.items[row].actionButtonFocus, 0, tab.items[row].checkCount() - 1) : -1;
        };
        Play next = playOf(kind, screen.m_launchMotions, p.turn);
        next.close = pickLaunchClose(screen.m_launchClose, p.turn % 2 ? LaunchClose::Circle : LaunchClose::Fade);
        if (const int box = boxOf(of.usual); box >= 0) {
            next.motion = launchMotionsOf(kind)[static_cast<std::size_t>(box)];
            next.shown = false;
        } else if (const int logo = boxOf(of.logos); logo >= 0) {
            next.motion = kLogoMotions[logo];
            next.shown = true;
        } else if (const int close = boxOf(of.close); close >= 0) {
            next.motion = LaunchMotion::Fall; // (one that leaves it to the screen)
            next.shown = false;
            next.close = close ? LaunchClose::Fade : LaunchClose::Circle;
        }
        if (next.motion == LaunchMotion::Open) {
            next.out = playOf(launchKindOf(p.game ? p.game->inside : BoxInside::Disc), screen.m_launchMotions, 0).motion;
            if (next.out == LaunchMotion::Scene) next.motion = LaunchMotion::Scene; // (as it does)
        }
        if (next == p.now) return;
        p.now = next;
        p.at = std::min(p.at, kSoon);
    };

    t.drawPicture = [&screen, player](nxui::Renderer& ren, const nxui::Rect& area, const nxui::Theme& theme, float opacity) {
        Player& p = *player;
        const bool portrait = screen.m_homeStrip.portrait;
        const float w = portrait ? 720.f : 1280.f, h = portrait ? 1280.f : 720.f, k = std::min(area.width / w, area.height / h);
        const nxui::Rect frame = around(area.center().x, area.center().y, w * k, h * k);
        ren.drawRect(frame, nxui::Color(0.f, 0.f, 0.f, opacity));
        ren.drawRoundedRectOutline(frame.expanded(2.f), theme.panelBorder.withAlpha(0.5f * opacity), 4.f, 2.f);
        if (!p.game || opacity < 0.99f) {
            p.seen = 0.f;
            return;
        }

        const Sample& game = *p.game;
        const Play& play = p.now;
        const RowShape shape = shapeOf(play.kind, screen.m_rowShape, game.cover != nullptr);
        const nxui::Texture* art = artShapeOf(shape) == RowShape::Tall && game.cover ? game.cover : game.icon;
        const auto colorOf = [&](RowShape of) {
            return GlossyIcon::shellColor(of, switchu::tones::apply(screen.m_shellColors[static_cast<std::size_t>(of)], game.titleId),
                                          game.color);
        };
        const RowTile tile = rowTile(shape);
        const auto placeOf = [&](int from) { // so many after the chosen one
            const int d = std::abs(from);
            const float scale = d == 0 ? tile.scaleFocus : d == 1 ? tile.scaleNear : tile.scaleFar;
            const float x = d == 0 ? 0.f : tile.stepFocus + static_cast<float>(d - 1) * tile.stepSide;
            return around(w * 0.5f + (from < 0 ? -x : x), h * 0.52f, tile.width * scale, tile.height * scale);
        };
        const nxui::Rect chosen = placeOf(0);

        LaunchAnimation::SceneLook scene;
        scene.picture = game.hero ? game.hero : game.icon; // (something to see, for a console with none)
        scene.logo = game.logo;
        scene.name = game.name;
        scene.font = screen.m_font;
        if (play.shown) {
            const float aspect = scene.logo ? static_cast<float>(scene.logo->width()) / static_cast<float>(std::max(1, scene.logo->height())) : 0.f;
            const float high = std::min(96.f, aspect > 0.f ? 360.f / aspect : 0.f);
            if (high > 0.f) scene.logoFrom = around(w * 0.5f, portrait ? 320.f : 92.f, high * aspect, high);
        }
        LaunchMotion motion = play.motion;
        if (!scene.picture && (motion == LaunchMotion::Scene || ontoScene(motion))) motion = LaunchMotion::Middle;

        std::optional<LaunchAnimation::ShellLook> shell;
        LaunchAnimation::TileLook flat;
        if (isShell(shape)) {
            shell.emplace();
            shell->shape = shape;
            shell->color = colorOf(shape);
            shell->motion = motion;
            shell->out = play.out;
            shell->close = play.close;
            shell->spine = game.spine;
            shell->inside = game.inside;
            shell->insideColor = colorOf(game.inside == BoxInside::Disc ? RowShape::Disc : RowShape::Cartridge);
            shell->icon = game.icon;
        } else if (motion != LaunchMotion::Middle) {
            flat.motion = motion;
            flat.setBack(theme.cursorNormal);
            flat.draw = [art, &theme](nxui::Renderer& r, const nxui::Rect& body, float turn, float alpha) {
                drawFlat(r, body, turn, alpha, art, theme);
            };
        }

        ren.pushClipRect(frame);
        ren.beginZoom({frame.x, frame.y}, k);
        // HOME, in a few lines: what has to be seen is the game.
        if (play.shown && scene.picture) {
            const float pw = static_cast<float>(scene.picture->width()), ph = static_cast<float>(scene.picture->height());
            const float fill = std::max(w / pw, h / ph);
            ren.drawTexture(scene.picture, around(w * 0.5f, h * 0.5f, pw * fill, ph * fill));
        } else {
            ren.drawGradientRect({0.f, 0.f, w, h}, theme.background, theme.backgroundAccent);
        }
        const nxui::Color grey = theme.textSecondary.withAlpha(0.3f);
        ren.drawRoundedRect({24.f, 20.f, 64.f, 64.f}, grey, 18.f);
        ren.drawRoundedRect({w - 184.f, 20.f, 160.f, 64.f}, grey, 18.f);
        ren.drawRoundedRect(around(w * 0.5f, chosen.bottom() + 62.f, 280.f, 44.f), grey, 14.f);

        LaunchAnimation& anim = p.anim;
        anim.setCanvasSize(w, h);
        anim.setRect({0.f, 0.f, w, h});
        // From its start each time: the pictures may be others than the last time.
        anim.start(chosen, art, 24.f, theme.panelBase, theme.panelBorder, 0, {}, {}, {}, false, shell, flat, std::move(scene));
        anim.update(std::clamp(p.at - kBefore, 0.f, p.length() - kBefore - kAfter - 0.001f));
        const float gone = anim.parting(), out = gone * gone * gone * 1500.f;
        for (int d = 3; d > 0; --d)
            for (const int side : {-1, 1}) {
                nxui::Rect body = placeOf(side * d);
                body.x += static_cast<float>(side) * out;
                const nxui::Color color = switchu::folders::schematicGame(d * side + 8, 1.f);
                if (shell) settings::shells::drawShell(ren, body, static_cast<float>(-side) * kCartridgeTurn, shape, shell->color, color, nullptr, 1.f);
                else ren.drawRoundedRect(body, color, 22.f);
            }
        anim.render(ren);
        anim.stop();
        if (p.seen < 0.25f) ren.drawRect({0.f, 0.f, w, h}, nxui::Color(0.f, 0.f, 0.f, 1.f - p.seen * 4.f));
        ren.endZoom();
        ren.popClipRect();
    };
    t.onUpdate(t, screen);
    return t;
}
