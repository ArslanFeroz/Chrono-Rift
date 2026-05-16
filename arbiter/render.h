#pragma once

// render ui helpers

#include <SFML/Graphics.hpp>
#include <unistd.h>
#include <signal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "../shared/shared_state.h"

static const unsigned WINDOW_W = 1600;
static const unsigned WINDOW_H = 900;

static const float BATTLE_W = 1180.0f;
static const float SIDE_X   = 1180.0f;
static const float SIDE_W   = 420.0f;

static const float ENEMY_LINE_Y  = 270.0f;
static const float PLAYER_LINE_Y = 705.0f;

static const float ENTITY_LEFT_MARGIN  = 90.0f;
static const float ENTITY_RIGHT_MARGIN = 90.0f;

static const char* FONT_PATH = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";

// render copy for one entity
struct RenderEntity {
    int id = -1;

    bool is_player = false;
    bool alive = false;
    bool inQ = false;

    int hp = 0;
    int max_hp = 1;

    int damage = 0;
    int speed = 0;

    int stamina = 0;
    int max_stamina = 1;

    bool isStunned = false;
    WeaponID waiting_for = WPN_NONE;

    int long_storage_count = 0;

    WeaponID inventory[INVENTORY_SIZE]{};
    WeaponID long_storage[MAX_LONG_STORAGE]{};
};

// full state copy for drawing
struct RenderSnapshot {
    GamePhase phase = PHASE_INIT;
    GameResult result = RESULT_NONE;

    int kills = 0;

    int num_players = 0;
    int num_enemies = 0;
    int total_entities = 0;

    int active_entity = -1;
    int pending_drop_count = 0;

    RenderEntity entities[MAX_ENTITIES]{};

    int log_head = 0;
    int log_count = 0;
    char log[32][128]{};
};

// sprite data for one character
struct EntitySprites {
    sf::Texture idleTexture;
    sf::Texture attackTexture;
    bool idleLoaded   = false;
    bool attackLoaded = false;

    std::vector<sf::IntRect> idleFrames;
    std::vector<sf::IntRect> attackFrames;

    float desiredHeight = 118.0f;
};

static const float ATTACK_FLASH_DURATION = 0.75f;

// keeps renderer local values
struct RendererState {
    bool initialized = false;

    sf::Texture backgrounds[3];
    bool bgLoaded[3] = {false, false, false};
    int chosenBg = 0;

    EntitySprites playerSprites[MAX_PLAYERS];
    EntitySprites enemySprites[9];

    float time = 0.0f;

    int sideTab = 0;

    float rosterScroll = 0.0f;
    float actionScroll = 0.0f;
    float logScroll    = 0.0f;

    int   prev_active_entity = -1;
    float attackFlash[MAX_ENTITIES] = {};
};

// changes phase enum to text
static inline const char* phaseToString(GamePhase p) {
    switch (p) {
        case PHASE_INIT: return "INIT";
        case PHASE_RUNNING: return "RUNNING";
        case PHASE_ULTIMATE_PAUSE: return "ULTIMATE PAUSE";
        case PHASE_GAME_OVER: return "GAME OVER";
        default: return "UNKNOWN";
    }
}

// changes result enum to text
static inline const char* resultToString(GameResult r) {
    switch (r) {
        case RESULT_NONE: return "NONE";
        case RESULT_WIN: return "WIN";
        case RESULT_LOSE: return "LOSE";
        case RESULT_QUIT: return "QUIT";
        default: return "UNKNOWN";
    }
}

// makes text object for ui
static inline sf::Text makeText(
    const sf::Font& font,
    const std::string& str,
    float x,
    float y,
    unsigned int size = 16,
    sf::Color color = sf::Color::White
) {
    sf::Text t;
    t.setFont(font);
    t.setString(str);
    t.setCharacterSize(size);
    t.setFillColor(color);
    t.setPosition(x, y);
    return t;
}

// draws a simple panel box
static inline void drawPanel(
    sf::RenderWindow& window,
    float x,
    float y,
    float w,
    float h,
    sf::Color fill = sf::Color(12, 15, 25, 225),
    sf::Color outline = sf::Color(150, 150, 170, 150)
) {
    sf::RectangleShape p(sf::Vector2f(w, h));
    p.setPosition(x, y);
    p.setFillColor(fill);
    p.setOutlineColor(outline);
    p.setOutlineThickness(1.0f);
    window.draw(p);
}

// draws hp or stamina bar
static inline void drawBar(
    sf::RenderWindow& window,
    float x,
    float y,
    float w,
    float h,
    int current,
    int max,
    sf::Color fill
) {
    if (max <= 0)
    {
        max = 1;
    }

    float ratio = static_cast<float>(current) / static_cast<float>(max);
    ratio = std::max(0.0f, std::min(1.0f, ratio));

    sf::RectangleShape bg(sf::Vector2f(w, h));
    bg.setPosition(x, y);
    bg.setFillColor(sf::Color(35, 35, 45, 230));
    bg.setOutlineColor(sf::Color(130, 130, 140, 210));
    bg.setOutlineThickness(1.0f);

    sf::RectangleShape fg(sf::Vector2f(w * ratio, h));
    fg.setPosition(x, y);
    fg.setFillColor(fill);

    window.draw(bg);
    window.draw(fg);
}

// calculates equal x space
static inline float evenlySpacedX(int index, int count, float left, float right)
{
    if (count <= 1)
    {
        return (left + right) / 2.0f;
    }

    float t = static_cast<float>(index) / static_cast<float>(count - 1);
    return left + (right - left) * t;
}

// finds file in resource folders
static inline std::string findResourcePath(const std::string& filename) {
    static const char* prefixes[] = {
        "resources/",
        "../resources/",
        ""
    };
    for (const char* prefix : prefixes) {
        std::string path = std::string(prefix) + filename;
        std::ifstream probe(path, std::ios::binary);
        if (probe.good())
        {
            return path;
        }
    }
    return std::string("resources/") + filename;
}

// loads texture from possible path
static inline bool loadTextureFlexible(sf::Texture& texture, const std::string& filename, bool smooth) {
    std::string path = findResourcePath(filename);
    if (!texture.loadFromFile(path))
    {
        return false;
    }
    texture.setSmooth(smooth);
    return true;
}

// loads image from possible path
static inline bool loadImageFlexible(sf::Image& image, const std::string& filename) {
    std::string path = findResourcePath(filename);
    return image.loadFromFile(path);
}

// checks visible pixels in a column
static inline bool columnHasVisibleAlpha(const sf::Image& img, unsigned x) {
    unsigned h = img.getSize().y;

    for (unsigned y = 0; y < h; y++) {
        sf::Color c = img.getPixel(x, y);

        if (c.a > 20)
        {
            return true;
        }
    }

    return false;
}

static inline std::vector<sf::IntRect> extractFramesFromIdleStrip(const sf::Image& img) {
    std::vector<sf::IntRect> frames;

    unsigned w = img.getSize().x;
    unsigned h = img.getSize().y;

    if (w == 0 || h == 0)
    {
        return frames;
    }

    int x = 0;

    while (x < static_cast<int>(w)) {
        while (x < static_cast<int>(w) && !columnHasVisibleAlpha(img, static_cast<unsigned>(x))) {
            x++;
        }

        if (x >= static_cast<int>(w))
        {
            break;
        }

        int startX = x;

        while (x < static_cast<int>(w) && columnHasVisibleAlpha(img, static_cast<unsigned>(x))) {
            x++;
        }

        int endX = x - 1;

        int frameW = endX - startX + 1;

        if (frameW >= 8)
        {
            int pad = 2;

            int rx = std::max(0, startX - pad);
            int rw = frameW + pad * 2;

            if (rx + rw > static_cast<int>(w))
            {
                rw = static_cast<int>(w) - rx;
            }

            frames.emplace_back(rx, 0, rw, static_cast<int>(h));
        }
    }

    return frames;
}

// gets frame for idle loop
static inline sf::IntRect getLoopingFrame(
    const std::vector<sf::IntRect>& frames,
    float timeValue,
    float fps = 5.0f
) {
    if (frames.empty())
    {
        return sf::IntRect(0, 0, 0, 0);
    }
    int count = static_cast<int>(frames.size());
    int idx   = static_cast<int>(timeValue * fps) % count;
    return frames[idx];
}

// gets frame for attack anim
static inline sf::IntRect getOneshotFrame(
    const std::vector<sf::IntRect>& frames,
    float progress
) {
    if (frames.empty())
    {
        return sf::IntRect(0, 0, 0, 0);
    }
    int count = static_cast<int>(frames.size());
    int idx   = static_cast<int>(progress * static_cast<float>(count));
    if (idx >= count)
    {
        idx = count - 1;
    }
    return frames[idx];
}

// loads the battle backgrounds
static inline void loadBackgrounds(RendererState& rs) {
    loadTextureFlexible(rs.backgrounds[0], "bg1.png", true);
    loadTextureFlexible(rs.backgrounds[1], "bg2.png", true);
    loadTextureFlexible(rs.backgrounds[2], "bg3.png", true);

    rs.bgLoaded[0] = rs.backgrounds[0].getSize().x > 0;
    rs.bgLoaded[1] = rs.backgrounds[1].getSize().x > 0;
    rs.bgLoaded[2] = rs.backgrounds[2].getSize().x > 0;

    std::vector<int> available;

    for (int i = 0; i < 3; i++) {
        if (rs.bgLoaded[i])
        {
            available.push_back(i);
        }
    }

    if (!available.empty())
    {
        std::mt19937 rng(static_cast<unsigned>(std::time(nullptr)));
        std::uniform_int_distribution<int> dist(0, static_cast<int>(available.size()) - 1);
        rs.chosenBg = available[dist(rng)];
    }
    else
    {
        rs.chosenBg = 0;
    }
}

// loads idle and attack sprites
static inline void loadEntitySprites(
    EntitySprites& es,
    const std::string& idleFile,
    const std::string& attackFile,
    float desiredHeight
) {
    es.desiredHeight = desiredHeight;

    {
        sf::Image img;
        if (loadImageFlexible(img, idleFile))
        {
            if (es.idleTexture.loadFromImage(img))
            {
                es.idleTexture.setSmooth(false);
                es.idleLoaded  = true;
                es.idleFrames  = extractFramesFromIdleStrip(img);
                if (es.idleFrames.empty())
                {
                    sf::Vector2u sz = img.getSize();
                    es.idleFrames.push_back(
                        sf::IntRect(0, 0, static_cast<int>(sz.x), static_cast<int>(sz.y)));
                }
            }
        }
    }

    {
        sf::Image img;
        if (loadImageFlexible(img, attackFile))
        {
            if (es.attackTexture.loadFromImage(img))
            {
                es.attackTexture.setSmooth(false);
                es.attackLoaded  = true;
                es.attackFrames  = extractFramesFromIdleStrip(img);
                if (es.attackFrames.empty())
                {
                    sf::Vector2u sz = img.getSize();
                    es.attackFrames.push_back(
                        sf::IntRect(0, 0, static_cast<int>(sz.x), static_cast<int>(sz.y)));
                }
            }
        }
    }
}

// loads all player sprites
static inline void loadPlayerSprites(RendererState& rs) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        std::string n = std::to_string(i + 1);
        loadEntitySprites(
            rs.playerSprites[i],
            "player" + n + "_idle.png",
            "player" + n + "_attack.png",
            118.0f
        );
    }
}

// fixes enemy six frame issue
static inline void fixEnemy6IdleFrames(RendererState& rs) {

    rs.enemySprites[5].idleFrames.clear();

    const int H = 88;

    rs.enemySprites[5].idleFrames.push_back(sf::IntRect(0,   0, 60, H));
    rs.enemySprites[5].idleFrames.push_back(sf::IntRect(60,  0, 52, H));
    rs.enemySprites[5].idleFrames.push_back(sf::IntRect(112, 0, 40, H));
    rs.enemySprites[5].idleFrames.push_back(sf::IntRect(152, 0, 47, H));
    rs.enemySprites[5].idleFrames.push_back(sf::IntRect(199, 0, 49, H));
    rs.enemySprites[5].idleFrames.push_back(sf::IntRect(248, 0, 47, H));
    rs.enemySprites[5].idleFrames.push_back(sf::IntRect(295, 0, 36, H));
    rs.enemySprites[5].idleFrames.push_back(sf::IntRect(331, 0, 45, H));
    rs.enemySprites[5].idleFrames.push_back(sf::IntRect(376, 0, 59, H));
}

// loads all enemy sprites
static inline void loadEnemySprites(RendererState& rs) {
    for (int i = 0; i < 9; i++) {
        std::string n = std::to_string(i + 1);
        loadEntitySprites(
            rs.enemySprites[i],
            "enemy" + n + "_idle.png",
            "enemy" + n + "_attack.png",
            118.0f
        );
    }

    fixEnemy6IdleFrames(rs);
}

// sets up renderer resources
static inline void initializeRenderer(RendererState& rs) {
    if (rs.initialized)
    {
        return;
    }

    loadBackgrounds(rs);
    loadPlayerSprites(rs);
    loadEnemySprites(rs);

    rs.initialized = true;
}

// copies shared state for display
static inline RenderSnapshot copySnapshotNoLock(SharedState* s) {
    RenderSnapshot snap{};

    if (!s)
    {
        return snap;
    }

    snap.phase = s->phase;
    snap.result = s->result;
    snap.kills = s->kills;

    snap.num_players = s->num_players;
    snap.num_enemies = s->num_enemies;
    snap.total_entities = s->num_players + s->num_enemies;

    if (snap.total_entities > MAX_ENTITIES)
    {
        snap.total_entities = MAX_ENTITIES;
    }

    snap.active_entity = s->active_entity;
    snap.pending_drop_count = s->pending_drop_count;

    for (int i = 0; i < snap.total_entities; i++) {
        const Entity& src = s->entities[i];
        RenderEntity& dst = snap.entities[i];

        dst.id = src.id;
        dst.is_player = src.is_player;
        dst.alive = src.alive;
        dst.inQ = src.inQ;

        dst.hp = src.hp;
        dst.max_hp = src.max_hp;

        dst.damage = src.damage;
        dst.speed = src.speed;

        dst.stamina = src.stamina;
        dst.max_stamina = src.max_stamina;

        dst.isStunned = src.isStunned;
        dst.waiting_for = src.waiting_for;
        dst.long_storage_count = src.long_storage_count;

        for (int j = 0; j < INVENTORY_SIZE; j++) {
            dst.inventory[j] = src.inventory[j];
        }

        for (int j = 0; j < MAX_LONG_STORAGE; j++) {
            dst.long_storage[j] = src.long_storage[j];
        }
    }

    snap.log_head = s->log_head;
    snap.log_count = s->log_count;

    for (int i = 0; i < 32; i++) {
        std::snprintf(snap.log[i], 128, "%s", s->log[i]);
    }

    return snap;
}

// makes inventory text short
static inline std::string inventorySummary(const WeaponID* inv, int maxChars = 45) {
    std::ostringstream out;
    bool first = true;

    int i = 0;

    while (i < INVENTORY_SIZE) {
        WeaponID w = inv[i];

        if (w == WPN_NONE)
        {
            i++;
            continue;
        }

        if (!first)
        {
            out << ", ";
        }
        out << WEAPON_TABLE[(int)w].name;
        first = false;

        int step = WEAPON_TABLE[(int)w].slot_size;
        if (step <= 0)
        {
            step = 1;
        }

        i += step;
    }

    std::string result;
    if (first)
    {
        result = "Empty";
    }
    else
    {
        result = out.str();
    }

    if ((int)result.size() > maxChars)
    {
        result = result.substr(0, std::max(0, maxChars - 3)) + "...";
    }

    return result;
}

// makes storage text short
static inline std::string longStorageSummary(const WeaponID* storage, int count, int maxChars = 45) {
    if (count <= 0)
    {
        return "Empty";
    }

    std::ostringstream out;

    for (int i = 0; i < count && i < MAX_LONG_STORAGE; i++) {
        WeaponID w = storage[i];

        if (w == WPN_NONE)
        {
            continue;
        }

        if (out.tellp() > 0)
        {
            out << ", ";
        }
        out << WEAPON_TABLE[(int)w].name;
    }

    std::string result = out.str();

    if (result.empty())
    {
        result = "Empty";
    }

    if ((int)result.size() > maxChars)
    {
        result = result.substr(0, std::max(0, maxChars - 3)) + "...";
    }

    return result;
}

// gets waiting artifact text
static inline std::string waitingForText(WeaponID w) {
    if (w == WPN_NONE)
    {
        return "-";
    }
    return WEAPON_TABLE[(int)w].name;
}

// draws background and shade
static inline void drawBackground(sf::RenderWindow& window, RendererState& rs) {
    if (rs.chosenBg >= 0 && rs.chosenBg < 3 && rs.bgLoaded[rs.chosenBg])
    {
        sf::Sprite bg(rs.backgrounds[rs.chosenBg]);

        sf::Vector2u sz = rs.backgrounds[rs.chosenBg].getSize();

        float sx = BATTLE_W / static_cast<float>(std::max(1u, sz.x));
        float sy = WINDOW_H / static_cast<float>(std::max(1u, sz.y));

        bg.setScale(sx, sy);
        bg.setPosition(0.0f, 0.0f);

        window.draw(bg);
    }
    else
    {
        sf::RectangleShape fallback(sf::Vector2f(BATTLE_W, WINDOW_H));
        fallback.setPosition(0.0f, 0.0f);
        fallback.setFillColor(sf::Color(52, 42, 34));
        window.draw(fallback);
    }

    sf::RectangleShape shade(sf::Vector2f(BATTLE_W, WINDOW_H));
    shade.setPosition(0.0f, 0.0f);
    shade.setFillColor(sf::Color(0, 0, 0, 55));
    window.draw(shade);
}

// draws small stats card
static inline void drawEntityMiniCard(
    sf::RenderWindow& window,
    const sf::Font& font,
    const RenderEntity& e,
    float centerX,
    float y,
    bool above
) {
    float w;
    if (e.is_player)
    {
        w = 190.0f;
    }
    else
    {
        w = 150.0f;
    }

    float h;
    if (e.is_player)
    {
        h = 82.0f;
    }
    else
    {
        h = 70.0f;
    }

    float x = centerX - w / 2.0f;

    float top;
    if (above)
    {
        top = y - h - 8.0f;
    }
    else
    {
        top = y + 12.0f;
    }

    sf::Color fill;
    if (e.is_player)
    {
        fill = sf::Color(10, 24, 48, 225);
    }
    else
    {
        fill = sf::Color(55, 24, 18, 225);
    }

    drawPanel(window, x, top, w, h, fill);

    std::string prefix;
    if (e.is_player)
    {
        prefix = "P";
    }
    else
    {
        prefix = "E";
    }

    std::ostringstream l1;
    l1 << prefix << e.id << "   HP " << e.hp << "/" << e.max_hp;

    std::ostringstream l2;
    l2 << "STM " << e.stamina << "/" << e.max_stamina
       << "   SPD " << e.speed;

    std::ostringstream l3;
    l3 << "ATK " << e.damage;

    if (e.inQ)
    {
        l3 << "   Q";
    }
    if (e.isStunned)
    {
        l3 << "   STUN";
    }

    window.draw(makeText(font, l1.str(), x + 7, top + 5, 12));
    window.draw(makeText(font, l2.str(), x + 7, top + 24, 12));
    window.draw(makeText(font, l3.str(), x + 7, top + 43, 12));

    drawBar(window, x + 7, top + h - 13, w - 14, 6, e.hp, e.max_hp, sf::Color(215, 55, 55));
}

// draws sprite with anim frame
static inline void drawEntitySprite(
    sf::RenderWindow& window,
    EntitySprites& es,
    bool isAttacking,
    float attackProgress,
    float time,
    float x,
    float groundY,
    bool flipH,
    bool isStunned,
    float bounce
) {
    sf::Texture* tex  = nullptr;
    sf::IntRect  rect;

    if (isAttacking && es.attackLoaded && !es.attackFrames.empty())
    {
        tex  = &es.attackTexture;
        rect = getOneshotFrame(es.attackFrames, attackProgress);
    }
    else if (es.idleLoaded && !es.idleFrames.empty())
    {
        tex  = &es.idleTexture;
        rect = getLoopingFrame(es.idleFrames, time);
    }

    if (!tex || rect.width <= 0 || rect.height <= 0)
    {
        return;
    }

    sf::Sprite sprite(*tex, rect);

    sprite.setOrigin(rect.width / 2.0f, static_cast<float>(rect.height));

    float scale = es.desiredHeight / static_cast<float>(std::max(1, rect.height));
    float scaleX;
    if (flipH)
    {
        scaleX = -scale;
    }
    else
    {
        scaleX = scale;
    }

    sprite.setScale(scaleX, scale);
    sprite.setPosition(x, groundY + bounce);

    sf::Color spriteColor;
    if (isStunned)
    {
        spriteColor = sf::Color(170, 170, 255);
    }
    else
    {
        spriteColor = sf::Color::White;
    }
    sprite.setColor(spriteColor);

    window.draw(sprite);
}

// draws one player on map
static inline void drawPlayer(
    sf::RenderWindow& window,
    RendererState& rs,
    const RenderEntity& e,
    int playerIdx,
    float x,
    float groundY,
    bool faceRight
) {
    if (playerIdx < 0 || playerIdx >= MAX_PLAYERS)
    {
        return;
    }

    EntitySprites& es = rs.playerSprites[playerIdx];

    if (!es.idleLoaded && !es.attackLoaded)
    {
        sf::RectangleShape fb(sf::Vector2f(48, 100));
        fb.setOrigin(24.0f, 100.0f);
        fb.setPosition(x, groundY);
        fb.setFillColor(sf::Color(70, 150, 230));
        window.draw(fb);
        return;
    }

    bool  isAttacking    = (rs.attackFlash[e.id] > 0.0f) && es.attackLoaded;
    float attackProgress = 0.0f;
    if (isAttacking)
    {
        attackProgress = 1.0f - rs.attackFlash[e.id] / ATTACK_FLASH_DURATION;
    }
    else
    {
        attackProgress = 0.0f;
    }
    float bounce = std::sin(rs.time * 5.5f + static_cast<float>(playerIdx)) * 1.2f;

    drawEntitySprite(window, es, isAttacking, attackProgress,
                     rs.time, x, groundY, !faceRight,
                     e.isStunned, bounce);
}

// draws one enemy on map
static inline void drawEnemy(
    sf::RenderWindow& window,
    RendererState& rs,
    const RenderEntity& e,
    int spriteIdx,
    float x,
    float groundY
) {

    auto drawFallback = [&]() {
        sf::CircleShape body(38.0f);
        body.setOrigin(38.0f, 76.0f);
        body.setPosition(x, groundY);
        body.setScale(1.0f, 1.45f);
        sf::Color fallbackColor;
        if (e.isStunned)
        {
            fallbackColor = sf::Color(110, 110, 210, 230);
        }
        else
        {
            fallbackColor = sf::Color(190, 65, 45, 230);
        }
        body.setFillColor(fallbackColor);
        body.setOutlineColor(sf::Color(255, 230, 180, 180));
        body.setOutlineThickness(2.0f);
        window.draw(body);
    };

    if (spriteIdx < 0 || spriteIdx >= 9)
    {
        drawFallback();
        return;
    }

    EntitySprites& es = rs.enemySprites[spriteIdx];

    if (!es.idleLoaded && !es.attackLoaded)
    {
        drawFallback();
        return;
    }

    bool  isAttacking    = (rs.attackFlash[e.id] > 0.0f) && es.attackLoaded;
    float attackProgress = 0.0f;
    if (isAttacking)
    {
        attackProgress = 1.0f - rs.attackFlash[e.id] / ATTACK_FLASH_DURATION;
    }
    else
    {
        attackProgress = 0.0f;
    }
    float bounce = std::sin(rs.time * 4.5f + static_cast<float>(spriteIdx)) * 1.0f;

    drawEntitySprite(window, es, isAttacking, attackProgress,
                     rs.time, x, groundY, true,
                     e.isStunned, bounce);
}

// draws active and queue ring
static inline void drawEntityRing(
    sf::RenderWindow& window,
    const RenderEntity& e,
    const RenderSnapshot& snap,
    float x,
    float groundY
) {
    sf::CircleShape ring(36.0f);
    ring.setOrigin(36.0f, 12.0f);
    ring.setScale(1.55f, 0.35f);
    ring.setPosition(x, groundY + 6.0f);
    ring.setFillColor(sf::Color::Transparent);

    if (e.id == snap.active_entity)
    {
        ring.setOutlineColor(sf::Color(80, 255, 100, 230));
        ring.setOutlineThickness(4.0f);
        window.draw(ring);
    }
    else if (e.inQ)
    {
        ring.setOutlineColor(sf::Color(255, 220, 70, 220));
        ring.setOutlineThickness(3.0f);
        window.draw(ring);
    }
}

// draws top game status
static inline void drawTopStatus(
    sf::RenderWindow& window,
    const sf::Font& font,
    const RenderSnapshot& snap
) {
    drawPanel(window, 12, 12, BATTLE_W - 24, 64, sf::Color(7, 10, 18, 210));

    window.draw(makeText(font, "Chrono Rift - Battle View", 28, 20, 26, sf::Color(255, 240, 205)));

    std::ostringstream line;
    line << "Phase: " << phaseToString(snap.phase)
         << "    Result: " << resultToString(snap.result)
         << "    Kills: " << snap.kills
         << "    Active: " << snap.active_entity
         << "    Drops: " << snap.pending_drop_count;

    window.draw(makeText(font, line.str(), 30, 52, 15, sf::Color(235, 235, 245)));
}

// draws state panel text
static inline void drawGameStateBox(
    sf::RenderWindow& window,
    const sf::Font& font,
    const RenderSnapshot& snap,
    float x,
    float y,
    float w,
    float h
) {
    drawPanel(window, x, y, w, h, sf::Color(22, 25, 35, 235));

    window.draw(makeText(font, "GAME STATE", x + 14, y + 10, 20, sf::Color(255, 240, 190)));

    window.draw(makeText(font, std::string("Phase: ") + phaseToString(snap.phase), x + 14, y + 42, 13));
    window.draw(makeText(font, std::string("Result: ") + resultToString(snap.result), x + 14, y + 64, 13));
    window.draw(makeText(font, "Kills: " + std::to_string(snap.kills), x + 14, y + 86, 13));
    window.draw(makeText(font, "Players: " + std::to_string(snap.num_players), x + 14, y + 108, 13));
    window.draw(makeText(font, "Enemies: " + std::to_string(snap.num_enemies), x + 150, y + 108, 13));
    window.draw(makeText(font, "Active Entity: " + std::to_string(snap.active_entity), x + 14, y + 130, 13));
    window.draw(makeText(font, "Pending Drops: " + std::to_string(snap.pending_drop_count), x + 150, y + 130, 13));
}

// draws project info panel
static inline void drawProjectInfo(
    sf::RenderWindow& window,
    const sf::Font& font,
    float x,
    float y,
    float w,
    float h
) {
    drawPanel(window, x, y, w, h, sf::Color(22, 25, 35, 235));

    window.draw(makeText(font, "PROJECT / RUBRIC INFO", x + 14, y + 12, 20, sf::Color(255, 240, 190)));

    float yy = y + 50;

    window.draw(makeText(font, "Process Model:", x + 14, yy, 14, sf::Color(255, 230, 160)));
    window.draw(makeText(font, "Arbiter + HIP + ASP processes", x + 30, yy + 22, 13));

    yy += 58;
    window.draw(makeText(font, "IPC:", x + 14, yy, 14, sf::Color(255, 230, 160)));
    window.draw(makeText(font, "Shared memory + semaphores", x + 30, yy + 22, 13));

    yy += 58;
    window.draw(makeText(font, "Scheduling:", x + 14, yy, 14, sf::Color(255, 230, 160)));
    window.draw(makeText(font, "Stamina-based serial execution", x + 30, yy + 22, 13));

    yy += 58;
    window.draw(makeText(font, "Signals:", x + 14, yy, 14, sf::Color(255, 230, 160)));
    window.draw(makeText(font, "Stun + Ultimate ASP suspension", x + 30, yy + 22, 13));

    yy += 58;
    window.draw(makeText(font, "Memory:", x + 14, yy, 14, sf::Color(255, 230, 160)));
    window.draw(makeText(font, "Inventory slots + long storage", x + 30, yy + 22, 13));

    yy += 58;
    window.draw(makeText(font, "Rendering:", x + 14, yy, 14, sf::Color(255, 230, 160)));
    window.draw(makeText(font, "Dedicated SFML render thread", x + 30, yy + 22, 13));
}

// draws action menu panel
static inline void drawActionMenu(
    sf::RenderWindow& window,
    const sf::Font& font,
    const RenderSnapshot& snap,
    float x,
    float y,
    float w,
    float h,
    float scroll = 0.0f
) {
    drawPanel(window, x, y, w, h, sf::Color(22, 25, 35, 235));

    window.draw(makeText(font, "ACTION MENU", x + 14, y + 10, 22, sf::Color(255, 240, 190)));
    window.draw(makeText(font, "This mirrors the terminal controls.", x + 14, y + 40, 11, sf::Color(190, 190, 200)));

    bool activeIsPlayer =
        snap.active_entity >= 0 &&
        snap.active_entity < snap.num_players &&
        snap.active_entity < snap.total_entities &&
        snap.entities[snap.active_entity].alive;

    float yy = y + 70 - scroll;
    float bottom = y + h - 15;

    if (!activeIsPlayer)
    {
        window.draw(makeText(font, "Waiting for active player turn...", x + 14, yy, 15));
        return;
    }

    const RenderEntity& p = snap.entities[snap.active_entity];

    if (yy > y + 45 && yy < bottom)
    {
        window.draw(makeText(font, "Active Player: P" + std::to_string(p.id), x + 14, yy, 16, sf::Color(120, 190, 255)));
    }

    yy += 36;

    const char* actions[] = {
        "[1] Attack Strike",
        "[2] Attack Exhaust",
        "[3] Use Weapon",
        "[4] Ultimate Ability",
        "[5] Swap In",
        "[6] Heal",
        "[7] Skip",
        "[8] Pick up Eclipse Relic",
        "[Q] Quit"
    };

    for (int i = 0; i < 9; i++) {
        if (yy > y + 45 && yy < bottom)
        {
            window.draw(makeText(font, actions[i], x + 22, yy, 15, sf::Color(235, 235, 240)));
        }

        yy += 30;
    }

    yy += 16;

    std::string inv = inventorySummary(p.inventory, 52);
    std::string storage = longStorageSummary(p.long_storage, p.long_storage_count, 52);

    if (yy > y + 45 && yy < bottom)
    {
        window.draw(makeText(font, "Inventory:", x + 14, yy, 15, sf::Color(255, 230, 160)));
    }

    yy += 25;

    if (yy > y + 45 && yy < bottom)
    {
        window.draw(makeText(font, inv, x + 22, yy, 13, sf::Color(220, 220, 230)));
    }

    yy += 40;

    if (yy > y + 45 && yy < bottom)
    {
        window.draw(makeText(font, "Long Storage:", x + 14, yy, 15, sf::Color(255, 230, 160)));
    }

    yy += 25;

    if (yy > y + 45 && yy < bottom)
    {
        window.draw(makeText(font, storage, x + 22, yy, 13, sf::Color(220, 220, 230)));
    }

    yy += 40;

    if (yy > y + 45 && yy < bottom)
    {
        window.draw(makeText(font, "Waiting For: " + waitingForText(p.waiting_for), x + 14, yy, 14, sf::Color(230, 230, 230)));
    }
}

// draws recent logs panel
static inline void drawRecentLog(
    sf::RenderWindow& window,
    const sf::Font& font,
    const RenderSnapshot& snap,
    float x,
    float y,
    float w,
    float h,
    float scroll = 0.0f
) {
    drawPanel(window, x, y, w, h, sf::Color(22, 25, 35, 235));

    window.draw(makeText(font, "RECENT LOG", x + 14, y + 10, 22, sf::Color(255, 240, 190)));
    window.draw(makeText(font, "Mouse wheel scrolls this panel", x + 14, y + 38, 11, sf::Color(180, 180, 190)));

    int lines = std::min(32, snap.log_head);

    int start = snap.log_head - lines;
    if (start < 0)
    {
        start = 0;
    }

    float yy = y + 68 - scroll;
    float bottom = y + h - 15;

    if (lines == 0)
    {
        window.draw(makeText(font, "No log entries yet.", x + 14, yy, 13, sf::Color(190, 190, 200)));
        return;
    }

    for (int i = 0; i < lines; i++) {
        int idx = (start + i) % 32;

        std::string msg = snap.log[idx];

        if (msg.size() > 55)
        {
            msg = msg.substr(0, 55) + "...";
        }

        if (yy > y + 50 && yy < bottom)
        {
            window.draw(makeText(font, msg, x + 14, yy, 12, sf::Color(225, 225, 230)));
        }

        yy += 26;
    }
}

// draws all entities list
static inline void drawRoster(
    sf::RenderWindow& window,
    const sf::Font& font,
    const RenderSnapshot& snap,
    float x,
    float y,
    float w,
    float h,
    float scroll = 0.0f
) {
    drawPanel(window, x, y, w, h, sf::Color(22, 25, 35, 235));

    window.draw(makeText(font, "FULL ROSTER", x + 14, y + 10, 22, sf::Color(255, 240, 190)));
    window.draw(makeText(font, "Mouse wheel scrolls this panel", x + 14, y + 38, 11, sf::Color(180, 180, 190)));

    float yy = y + 68 - scroll;
    float bottom = y + h - 15;

    for (int i = 0; i < snap.total_entities; i++) {
        const RenderEntity& e = snap.entities[i];

        if (yy > y + 50 && yy < bottom - 70)
        {
            std::string tag;
            if (e.is_player)
            {
                tag = "P";
            }
            else
            {
                tag = "E";
            }
            tag += std::to_string(e.id);

            sf::Color tagColor;
            if (e.is_player)
            {
                tagColor = sf::Color(130, 195, 255);
            }
            else
            {
                tagColor = sf::Color(255, 165, 110);
            }

            std::ostringstream l1;
            l1 << tag << "  HP " << e.hp << "/" << e.max_hp
               << "  ST " << e.stamina << "/" << e.max_stamina;

            std::string aliveText;
            if (e.alive)
            {
                aliveText = "Alive";
            }
            else
            {
                aliveText = "Dead";
            }

            std::ostringstream l2;
            l2 << "ATK " << e.damage
               << "  SPD " << e.speed
               << "  " << aliveText;

            if (e.inQ)
            {
                l2 << "  Q";
            }
            if (e.isStunned)
            {
                l2 << "  STUN";
            }

            std::string inv = inventorySummary(e.inventory, 48);
            std::string storage = longStorageSummary(e.long_storage, e.long_storage_count, 48);
            std::string wait = waitingForText(e.waiting_for);

            window.draw(makeText(font, l1.str(), x + 14, yy, 12, tagColor));
            window.draw(makeText(font, l2.str(), x + 14, yy + 16, 11, sf::Color(225, 225, 230)));
            window.draw(makeText(font, "Inv: " + inv, x + 14, yy + 31, 10, sf::Color(200, 200, 210)));
            window.draw(makeText(font, "Storage: " + storage, x + 14, yy + 45, 10, sf::Color(200, 200, 210)));
            window.draw(makeText(font, "Waiting For: " + wait, x + 14, yy + 59, 10, sf::Color(200, 200, 210)));
        }

        yy += 84.0f;
    }
}

// draws battle field entities
static inline void drawBattlefield(
    sf::RenderWindow& window,
    const sf::Font& font,
    RendererState& rs,
    const RenderSnapshot& snap
) {
    drawBackground(window, rs);
    drawTopStatus(window, font, snap);

    sf::RectangleShape mid(sf::Vector2f(BATTLE_W - 100.0f, 2.0f));
    mid.setPosition(50.0f, 455.0f);
    mid.setFillColor(sf::Color(255, 255, 255, 55));
    window.draw(mid);

    float centerX = BATTLE_W / 2.0f;

    int enemyDrawIndex = 0;

    for (int i = snap.num_players; i < snap.total_entities; i++) {
        const RenderEntity& e = snap.entities[i];

        if (!e.alive)
        {
            continue;
        }

        int spriteIdx = enemyDrawIndex;

        float x = evenlySpacedX(
            enemyDrawIndex,
            std::max(1, snap.num_enemies),
            ENTITY_LEFT_MARGIN,
            BATTLE_W - ENTITY_RIGHT_MARGIN
        );

        enemyDrawIndex++;

        drawEntityMiniCard(window, font, e, x, ENEMY_LINE_Y - 75.0f, true);
        drawEnemy(window, rs, e, spriteIdx, x, ENEMY_LINE_Y);
        drawEntityRing(window, e, snap, x, ENEMY_LINE_Y);
    }

    for (int i = 0; i < snap.num_players; i++) {
        const RenderEntity& e = snap.entities[i];

        if (!e.alive)
        {
            continue;
        }

        float x = evenlySpacedX(
            i,
            std::max(1, snap.num_players),
            ENTITY_LEFT_MARGIN + 130.0f,
            BATTLE_W - ENTITY_RIGHT_MARGIN - 130.0f
        );

        bool faceRight = x < centerX;

        drawEntityMiniCard(window, font, e, x, PLAYER_LINE_Y, false);
        drawPlayer(window, rs, e, i, x, PLAYER_LINE_Y, faceRight);
        drawEntityRing(window, e, snap, x, PLAYER_LINE_Y);
    }
}

// draws right side panel
static inline void drawSidePanel(
    sf::RenderWindow& window,
    const sf::Font& font,
    const RenderSnapshot& snap,
    RendererState& rs
) {
    drawPanel(window, SIDE_X, 0, SIDE_W, WINDOW_H, sf::Color(10, 12, 20, 245));

    float x = SIDE_X + 10.0f;
    float w = SIDE_W - 20.0f;

    drawPanel(window, x, 10, w, 48, sf::Color(18, 21, 31, 245));

    const char* tabs[] = {
        "[1] State",
        "[2] Menu",
        "[3] Roster",
        "[4] Logs"
    };

    float tx = x + 10.0f;

    for (int i = 0; i < 4; i++) {
        sf::Color c;
        if (rs.sideTab == i)
        {
            c = sf::Color(255, 230, 120);
        }
        else
        {
            c = sf::Color(210, 210, 220);
        }

        window.draw(makeText(font, tabs[i], tx, 25, 13, c));
        tx += 92.0f;
    }

    float bodyY = 70.0f;
    float bodyH = WINDOW_H - 80.0f;

    if (rs.sideTab == 0)
    {
        drawGameStateBox(window, font, snap, x, bodyY, w, 170);
        drawProjectInfo(window, font, x, bodyY + 190, w, bodyH - 190);
    }
    else if (rs.sideTab == 1)
    {
        drawActionMenu(window, font, snap, x, bodyY, w, bodyH, rs.actionScroll);
    }
    else if (rs.sideTab == 2)
    {
        drawRoster(window, font, snap, x, bodyY, w, bodyH, rs.rosterScroll);
    }
    else
    {
        drawRecentLog(window, font, snap, x, bodyY, w, bodyH, rs.logScroll);
    }
}

// main render thread loop
static inline void* sfml_render_thread(void* arg) {
    SharedState* s = static_cast<SharedState*>(arg);

    sf::RenderWindow window(
        sf::VideoMode(WINDOW_W, WINDOW_H),
        "Chrono Rift - SFML Renderer"
    );

    window.setFramerateLimit(60);

    sf::Font font;

    if (!font.loadFromFile(FONT_PATH))
    {
        return nullptr;
    }

    RendererState rs;
    initializeRenderer(rs);

    sf::Clock clock;

    while (window.isOpen()) {
        float dt = clock.restart().asSeconds();

        if (dt > 0.1f)
        {
            dt = 0.1f;
        }

        rs.time += dt;

        sf::Event event;

        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed)
            {
                window.close();

                s->phase = PHASE_GAME_OVER;
                s->result = RESULT_QUIT;

                if (s->hip_pid > 0)
                {
                    kill(s->hip_pid, SIGTERM);
                }
                if (s->asp_pid > 0)
                {
                    kill(s->asp_pid, SIGTERM);
                }
            }

            if (event.type == sf::Event::KeyPressed)
            {
                if (event.key.code == sf::Keyboard::Num1)
                {
                    rs.sideTab = 0;
                }
                if (event.key.code == sf::Keyboard::Num2)
                {
                    rs.sideTab = 1;
                }
                if (event.key.code == sf::Keyboard::Num3)
                {
                    rs.sideTab = 2;
                }
                if (event.key.code == sf::Keyboard::Num4)
                {
                    rs.sideTab = 3;
                }
            }

            if (event.type == sf::Event::MouseWheelScrolled)
            {
                float delta = event.mouseWheelScroll.delta;

                if (rs.sideTab == 1)
                {
                    rs.actionScroll -= delta * 38.0f;
                    if (rs.actionScroll < 0.0f)
                    {
                        rs.actionScroll = 0.0f;
                    }
                    if (rs.actionScroll > 500.0f)
                    {
                        rs.actionScroll = 500.0f;
                    }
                }

                if (rs.sideTab == 2)
                {
                    rs.rosterScroll -= delta * 38.0f;
                    if (rs.rosterScroll < 0.0f)
                    {
                        rs.rosterScroll = 0.0f;
                    }
                    if (rs.rosterScroll > 1200.0f)
                    {
                        rs.rosterScroll = 1200.0f;
                    }
                }

                if (rs.sideTab == 3)
                {
                    rs.logScroll -= delta * 38.0f;
                    if (rs.logScroll < 0.0f)
                    {
                        rs.logScroll = 0.0f;
                    }
                    if (rs.logScroll > 700.0f)
                    {
                        rs.logScroll = 700.0f;
                    }
                }
            }
        }

        RenderSnapshot snap = copySnapshotNoLock(s);

        if (snap.active_entity != rs.prev_active_entity)
        {
            int prev = rs.prev_active_entity;
            if (prev >= 0 && prev < MAX_ENTITIES)
            {
                rs.attackFlash[prev] = ATTACK_FLASH_DURATION;
            }
            rs.prev_active_entity = snap.active_entity;
        }

        for (int i = 0; i < MAX_ENTITIES; i++) {
            if (rs.attackFlash[i] > 0.0f)
            {
                rs.attackFlash[i] -= dt;
                if (rs.attackFlash[i] < 0.0f)
                {
                    rs.attackFlash[i] = 0.0f;
                }
            }
        }

        window.clear(sf::Color(8, 10, 14));

        drawBattlefield(window, font, rs, snap);
        drawSidePanel(window, font, snap, rs);

        if (snap.phase == PHASE_GAME_OVER)
        {
            std::string finalMsg = "GAME OVER";

            if (snap.result == RESULT_WIN)
            {
                finalMsg = "YOU WIN!";
            }
            else if (snap.result == RESULT_LOSE)
            {
                finalMsg = "YOU LOSE!";
            }
            else if (snap.result == RESULT_QUIT)
            {
                finalMsg = "QUIT";
            }

            drawPanel(window, 380, 365, 440, 120, sf::Color(0, 0, 0, 230));
            window.draw(makeText(font, finalMsg, 500, 400, 44, sf::Color(255, 230, 120)));
        }

        window.display();

        if (snap.phase == PHASE_GAME_OVER)
        {
            sf::sleep(sf::seconds(2.0f));
            window.close();
        }
    }

    return nullptr;
}
