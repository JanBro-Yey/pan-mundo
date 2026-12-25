#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelBrowserLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/OverlayManager.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/GameStatsManager.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/GJSearchObject.hpp>
#include <Geode/binding/LevelInfoLayer.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <algorithm>
#include <cmath>
#include <deque>
#include <random>

using namespace geode::prelude;

static std::mt19937 rng{std::random_device{}()};
static int entero(int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); }

static int puntos() { return Mod::get()->getSavedValue<int>("puntos", 0); }
static void sumar(int n) { Mod::get()->setSavedValue<int>("puntos", std::max(0, puntos() + n)); }
static bool tiene(std::string const& id) { return Mod::get()->getSavedValue<bool>("tiene-" + id, false); }
static bool activo(std::string const& id) { return tiene(id) && !Mod::get()->getSavedValue<bool>("off-" + id, false); }
static void aviso(std::string const& t) { Notification::create(t, NotificationIcon::Info, 1.5f)->show(); }

static CCNode* dibujarPan(bool enojado = false) {
    auto d = CCDrawNode::create();
    ccColor4F corteza{.55f, .3f, .1f, 1.f}, miga{.96f, .78f, .45f, 1.f};
    ccColor4F negro{0.f, 0.f, 0.f, 1.f}, rojo{.9f, 0.f, 0.f, 1.f};
    d->drawDot({-9.f, 8.f}, 15.f, corteza);
    d->drawDot({9.f, 8.f}, 15.f, corteza);
    d->drawSegment({-9.f, -8.f}, {9.f, -8.f}, 14.f, corteza);
    d->drawDot({-8.f, 7.f}, 12.f, miga);
    d->drawDot({8.f, 7.f}, 12.f, miga);
    d->drawSegment({-9.f, -7.f}, {9.f, -7.f}, 11.f, miga);
    d->drawDot({-7.f, 2.f}, 3.f, enojado ? rojo : negro);
    d->drawDot({7.f, 2.f}, 3.f, enojado ? rojo : negro);
    d->drawSegment({-5.f, -8.f}, {5.f, -8.f}, enojado ? 3.f : 1.5f, negro);
    if (enojado) {
        d->drawSegment({-13.f, 11.f}, {-3.f, 6.f}, 2.f, negro);
        d->drawSegment({13.f, 11.f}, {3.f, 6.f}, 2.f, negro);
    }
    return d;
}

static CCNode* iconoPan(bool enojado = false) {
    auto n = CCNode::create();
    n->setContentSize({46.f, 46.f});
    auto p = dibujarPan(enojado);
    p->setPosition({23.f, 23.f});
    n->addChild(p);
    return n;
}

static void texto(CCNode* padre, std::string const& t, CCPoint pos, float escala, char const* fuente = "bigFont.fnt") {
    auto l = CCLabelBMFont::create(t.c_str(), fuente);
    l->setPosition(pos);
    l->setScale(escala);
    padre->addChild(l, 5);
}

static ButtonSprite* boton(char const* t, char const* textura, float escala = .8f) {
    return ButtonSprite::create(t, "bigFont.fnt", textura, escala);
}

static void fondo(CCNode* capa, ccColor3B color) {
    auto win = CCDirector::get()->getWinSize();
    auto bg = CCSprite::create("GJ_gradientBG.png");
    bg->setAnchorPoint({0.f, 0.f});
    bg->setScaleX(win.width / bg->getContentSize().width);
    bg->setScaleY(win.height / bg->getContentSize().height);
    bg->setColor(color);
    capa->addChild(bg, -5);
}

template <class T>
static void abrir() {
    auto p = new T();
    if (p->init()) {
        p->autorelease();
        p->show();
    } else delete p;
}

template <class T>
static void irA() {
    auto capa = new T();
    if (capa->init()) {
        capa->autorelease();
        auto escena = CCScene::create();
        escena->addChild(capa);
        CCDirector::get()->replaceScene(CCTransitionFade::create(.4f, escena));
    } else delete capa;
}

// ---------- MISIONES ----------
struct Mision { char const* stat; int meta; int premio; char const* texto; };
static Mision const MISIONES[] = {
    {"6", 5, 40, "Consigue 5 estrellas"},
    {"6", 15, 90, "Consigue 15 estrellas"},
    {"1", 200, 30, "Salta 200 veces"},
    {"2", 30, 30, "Haz 30 intentos"},
    {"4", 2, 50, "Pasa 2 niveles online"},
    {"14", 100, 40, "Junta 100 orbs"},
    {"13", 5, 40, "Junta 5 diamantes"},
    {"9", 3, 35, "Destruye 3 jugadores"},
};

static int stat(char const* s) { return GameStatsManager::sharedState()->getStat(s); }

static void nuevaMision(int hueco) {
    auto mod = Mod::get();
    int i;
    bool repetida;
    do {
        i = entero(0, 7);
        repetida = false;
        for (int k = 0; k < 3; k++)
            if (mod->getSavedValue<int>(fmt::format("m{}", k), -1) == i) repetida = true;
    } while (repetida);
    mod->setSavedValue<int>(fmt::format("m{}", hueco), i);
    mod->setSavedValue<int>(fmt::format("base{}", hueco), stat(MISIONES[i].stat));
}

class Misiones : public geode::Popup {
    CCNode* m_lista = nullptr;
public:
    bool init() {
        if (!Popup::init(340.f, 230.f)) return false;
        this->setTitle("Quests");
        for (int k = 0; k < 3; k++)
            if (Mod::get()->getSavedValue<int>(fmt::format("m{}", k), -1) < 0) nuevaMision(k);
        pintar();
        return true;
    }
    void pintar() {
        if (m_lista) m_lista->removeFromParent();
        m_lista = CCNode::create();
        m_mainLayer->addChild(m_lista);
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_lista->addChild(menu);
        for (int k = 0; k < 3; k++) {
            int i = Mod::get()->getSavedValue<int>(fmt::format("m{}", k), 0);
            auto const& m = MISIONES[i];
            int va = std::clamp(stat(m.stat) - Mod::get()->getSavedValue<int>(fmt::format("base{}", k), 0), 0, m.meta);
            float y = 160.f - k * 55.f;
            texto(m_lista, m.texto, {120.f, y + 10.f}, .4f);
            texto(m_lista, fmt::format("{}/{}  (+{} pts)", va, m.meta, m.premio), {120.f, y - 10.f}, .5f, "goldFont.fnt");
            auto b = CCMenuItemSpriteExtra::create(
                boton("Cobrar", va >= m.meta ? "GJ_button_01.png" : "GJ_button_04.png", .6f),
                this, menu_selector(Misiones::cobrar));
            b->setTag(k);
            b->setPosition({285.f, y});
            menu->addChild(b);
        }
    }
    void cobrar(CCObject* s) {
        int k = s->getTag();
        auto const& m = MISIONES[Mod::get()->getSavedValue<int>(fmt::format("m{}", k), 0)];
        if (stat(m.stat) - Mod::get()->getSavedValue<int>(fmt::format("base{}", k), 0) < m.meta) {
            aviso("Todavia no, flojo");
            return;
        }
        sumar(m.premio);
        aviso(fmt::format("+{} pan points", m.premio));
        nuevaMision(k);
        pintar();
    }
};

// ---------- PONG ----------
class Pong : public geode::Popup {
    CCNode* m_campo = nullptr;
    CCNode* m_bola = nullptr;
    CCNode* m_pan = nullptr;
    CCLayerColor* m_pala = nullptr;
    CCLabelBMFont* m_marcador = nullptr;
    CCPoint m_vel;
    int m_tu = 0, m_el = 0;
public:
    bool init() {
        if (!Popup::init(340.f, 240.f)) return false;
        this->setTitle("Pong vs Pan");
        m_campo = CCLayerColor::create({0, 0, 0, 150}, 300.f, 170.f);
        m_campo->setPosition({20.f, 20.f});
        m_mainLayer->addChild(m_campo);
        m_pala = CCLayerColor::create({255, 255, 255, 255}, 8.f, 40.f);
        m_pala->setPosition({8.f, 65.f});
        m_campo->addChild(m_pala);
        m_pan = dibujarPan(true);
        m_pan->setPosition({275.f, 85.f});
        m_campo->addChild(m_pan);
        m_bola = CCLayerColor::create({255, 220, 0, 255}, 8.f, 8.f);
        m_campo->addChild(m_bola);
        m_marcador = CCLabelBMFont::create("0 - 0", "bigFont.fnt");
        m_marcador->setScale(.5f);
        m_marcador->setPosition({170.f, 202.f});
        m_mainLayer->addChild(m_marcador);
        saque();
        this->scheduleUpdate();
        return true;
    }
    void saque() {
        m_bola->setPosition({146.f, 81.f});
        m_vel = ccp(entero(0, 1) ? 130.f : -130.f, static_cast<float>(entero(-90, 90)));
    }
    void ccTouchMoved(CCTouch* t, CCEvent*) override {
        float y = m_campo->convertToNodeSpace(t->getLocation()).y - 20.f;
        m_pala->setPositionY(std::clamp(y, 0.f, 130.f));
    }
    void update(float dt) override {
        auto p = m_bola->getPosition() + m_vel * dt;
        if (p.y < 0.f || p.y > 162.f) {
            m_vel.y = -m_vel.y;
            p.y = std::clamp(p.y, 0.f, 162.f);
        }
        float yPan = m_pan->getPositionY();
        m_pan->setPositionY(yPan + std::clamp(p.y - yPan, -85.f * dt, 85.f * dt));
        if (m_vel.x < 0 && p.x < 16.f && p.x > 4.f && std::fabs(p.y - (m_pala->getPositionY() + 16.f)) < 26.f) {
            m_vel.x = -m_vel.x * 1.07f;
            m_vel.y = (p.y - (m_pala->getPositionY() + 16.f)) * 6.f;
        }
        if (m_vel.x > 0 && p.x > 248.f && p.x < 262.f && std::fabs(p.y - m_pan->getPositionY()) < 26.f) m_vel.x = -m_vel.x;
        m_bola->setPosition(p);
        if (p.x < -8.f || p.x > 300.f) {
            (p.x < 0 ? m_el : m_tu)++;
            m_marcador->setString(fmt::format("{} - {}", m_tu, m_el).c_str());
            saque();
        }
    }
};

// ---------- SNAKE ----------
class Snake : public geode::Popup {
    CCNode* m_campo = nullptr;
    std::deque<std::pair<int, int>> m_cuerpo;
    std::pair<int, int> m_comida{10, 5}, m_dir{1, 0}, m_sig{1, 0};
public:
    bool init() {
        if (!Popup::init(360.f, 240.f)) return false;
        this->setTitle("Pan Snake");
        m_campo = CCLayerColor::create({150, 180, 60, 255}, 224.f, 160.f);
        m_campo->setPosition({15.f, 35.f});
        m_mainLayer->addChild(m_campo);
        char const* flechas[] = {"^", "v", "<", ">"};
        CCPoint pos[] = {{300.f, 160.f}, {300.f, 60.f}, {270.f, 110.f}, {330.f, 110.f}};
        for (int i = 0; i < 4; i++) {
            auto b = CCMenuItemSpriteExtra::create(boton(flechas[i], "GJ_button_01.png"), this, menu_selector(Snake::girar));
            b->setTag(i);
            m_buttonMenu->addChildAtPosition(b, Anchor::BottomLeft, pos[i]);
        }
        reiniciar();
        this->schedule(schedule_selector(Snake::paso), .25f);
        return true;
    }
    void reiniciar() {
        m_cuerpo = {{3, 5}, {2, 5}};
        m_dir = m_sig = {1, 0};
    }
    void girar(CCObject* s) {
        std::pair<int, int> d[] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}};
        auto n = d[s->getTag()];
        if (n.first != -m_dir.first || n.second != -m_dir.second) m_sig = n;
    }
    void paso(float) {
        m_dir = m_sig;
        std::pair<int, int> c{m_cuerpo.front().first + m_dir.first, m_cuerpo.front().second + m_dir.second};
        if (c.first < 0 || c.first > 15 || c.second < 0 || c.second > 9 ||
            std::find(m_cuerpo.begin(), m_cuerpo.end(), c) != m_cuerpo.end()) {
            aviso(fmt::format("Moriste. Largo: {}", m_cuerpo.size()));
            reiniciar();
        } else {
            m_cuerpo.push_front(c);
            if (c == m_comida) m_comida = {entero(0, 15), entero(0, 9)};
            else m_cuerpo.pop_back();
        }
        m_campo->removeAllChildren();
        for (auto const& s : m_cuerpo) {
            auto p = dibujarPan();
            p->setScale(.3f);
            p->setPosition({s.first * 14.f + 7.f, s.second * 16.f + 8.f});
            m_campo->addChild(p);
        }
        auto f = CCDrawNode::create();
        f->drawDot({m_comida.first * 14.f + 7.f, m_comida.second * 16.f + 8.f}, 5.f, {1.f, 0.f, 0.f, 1.f});
        m_campo->addChild(f);
    }
};

// ---------- RULETA ----------
class Ruleta : public geode::Popup {
    CCNode* m_rueda = nullptr;
    CCLabelBMFont* m_total = nullptr;
    int m_cae = 0;
    bool m_girando = false;
    // 0 verde, 1 rojo, 2 nada, 3 dorado
    static constexpr int TIPOS[8] = {0, 1, 2, 0, 3, 1, 2, 0};
public:
    bool init() {
        if (!Popup::init(280.f, 260.f)) return false;
        this->setTitle("Spin Wheel");
        ccColor4F colores[] = {{.1f, .8f, .2f, 1.f}, {.9f, .1f, .1f, 1.f}, {.3f, .18f, .08f, 1.f}, {1.f, .82f, 0.f, 1.f}};
        m_rueda = CCNode::create();
        m_rueda->setPosition({140.f, 135.f});
        m_mainLayer->addChild(m_rueda);
        for (int i = 0; i < 8; i++) {
            auto d = CCDrawNode::create();
            CCPoint v[5];
            v[0] = ccp(0.f, 0.f);
            for (int j = 0; j < 4; j++) {
                float a = (i * 45.f + j * 15.f) * 3.14159265f / 180.f;
                v[j + 1] = ccp(75.f * std::sin(a), 75.f * std::cos(a));
            }
            d->drawPolygon(v, 5, colores[TIPOS[i]], .5f, {0.f, 0.f, 0.f, 1.f});
            m_rueda->addChild(d);
        }
        texto(m_mainLayer, "v", {140.f, 218.f}, .8f);
        m_total = CCLabelBMFont::create(fmt::format("{} pts", puntos()).c_str(), "goldFont.fnt");
        m_total->setScale(.6f);
        m_total->setPosition({45.f, 30.f});
        m_mainLayer->addChild(m_total);
        auto b = CCMenuItemSpriteExtra::create(boton("SPIN", "GJ_button_01.png"), this, menu_selector(Ruleta::girar));
        m_buttonMenu->addChildAtPosition(b, Anchor::Bottom, {0.f, 30.f});
        return true;
    }
    void girar(CCObject*) {
        if (m_girando) return;
        m_girando = true;
        m_cae = entero(0, 7);
        float meta = 360.f - (m_cae * 45.f + 22.5f);
        float delta = 1800.f + meta - std::fmod(m_rueda->getRotation(), 360.f);
        m_rueda->runAction(CCSequence::create(
            CCEaseOut::create(CCRotateBy::create(3.f, delta), 3.f),
            CCCallFunc::create(this, callfunc_selector(Ruleta::fin)), nullptr));
    }
    void fin() {
        m_girando = false;
        int premios[] = {15, -10, 0, 50};
        int p = premios[TIPOS[m_cae]];
        sumar(p);
        m_total->setString(fmt::format("{} pts", puntos()).c_str());
        aviso(p > 0 ? fmt::format("Ganaste {}!", p) : p < 0 ? std::string("Perdiste 10, jaja") : std::string("Nada de nada"));
    }
};

class Juegos : public geode::Popup {
public:
    bool init() {
        if (!Popup::init(260.f, 200.f)) return false;
        this->setTitle("Minigames");
        auto poner = [&](char const* t, SEL_MenuHandler f, float y) {
            auto b = CCMenuItemSpriteExtra::create(boton(t, "GJ_button_02.png"), this, f);
            m_buttonMenu->addChildAtPosition(b, Anchor::Center, {0.f, y});
        };
        poner("Pong", menu_selector(Juegos::pong), 35.f);
        poner("Snake", menu_selector(Juegos::snake), -10.f);
        poner("Spin Wheel", menu_selector(Juegos::rueda), -55.f);
        return true;
    }
    void pong(CCObject*) { abrir<Pong>(); }
    void snake(CCObject*) { abrir<Snake>(); }
    void rueda(CCObject*) { abrir<Ruleta>(); }
};

// ---------- TIENDA ----------
struct Cosa { char const* id; char const* nombre; int precio; float x; float y; };
static Cosa const COSAS[] = {
    {"titulo", "Pan titulo", 40, -140.f, 40.f},
    {"icono", "Pan icono", 50, -140.f, 0.f},
    {"botones", "Pan botones", 60, -140.f, -40.f},
    {"fondo", "Pan fondo", 70, -140.f, -80.f},
    {"susto", "Jumpscare", 90, 0.f, 40.f},
    {"juegos", "Minigames", 100, 0.f, 0.f},
    {"lluvia", "Lluvia de pan", 80, 140.f, 40.f},
};

static bool g_grief = false;

class Tienda : public CCLayer {
    CCNode* m_cosas = nullptr;
public:
    bool init() override {
        if (!CCLayer::init()) return false;
        fondo(this, {120, 60, 160});
        this->setKeypadEnabled(true);
        FMODAudioEngine::sharedEngine()->playMusic("shop.mp3", true, 0.f, 0);
        pintar();
        return true;
    }
    void pintar() {
        if (m_cosas) m_cosas->removeFromParent();
        m_cosas = CCNode::create();
        this->addChild(m_cosas);
        auto win = CCDirector::get()->getWinSize();
        CCPoint c = ccp(win.width / 2, win.height / 2);
        texto(m_cosas, fmt::format("{} Pan Points", puntos()), c + ccp(0.f, 125.f), .8f, "goldFont.fnt");
        texto(m_cosas, "PAN", c + ccp(-140.f, 85.f), .7f);
        texto(m_cosas, "GAMES", c + ccp(0.f, 85.f), .7f);
        texto(m_cosas, "FUNNY", c + ccp(140.f, 85.f), .7f);
        auto menu = CCMenu::create();
        menu->setPosition(c);
        m_cosas->addChild(menu);
        for (int i = 0; i < 7; i++) {
            auto const& k = COSAS[i];
            auto t = !tiene(k.id) ? fmt::format("{} {}", k.nombre, k.precio)
                : fmt::format("{} {}", k.nombre, activo(k.id) ? "ON" : "OFF");
            auto b = CCMenuItemSpriteExtra::create(
                boton(t.c_str(), tiene(k.id) ? "GJ_button_01.png" : "GJ_button_04.png", .5f),
                this, menu_selector(Tienda::comprar));
            b->setTag(i);
            b->setPosition({k.x, k.y});
            menu->addChild(b);
        }
        auto x = CCMenuItemSpriteExtra::create(
            CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png"), this, menu_selector(Tienda::salir));
        x->setPosition({-win.width / 2 + 30.f, win.height / 2 - 30.f});
        menu->addChild(x);
    }
    void comprar(CCObject* s) {
        auto const& k = COSAS[s->getTag()];
        std::string id = k.id;
        if (tiene(id)) {
            Mod::get()->setSavedValue<bool>("off-" + id, activo(id));
        } else if (puntos() >= k.precio) {
            sumar(-k.precio);
            Mod::get()->setSavedValue<bool>("tiene-" + id, true);
            aviso("Comprado!");
        } else {
            aviso("No te alcanza, pobre");
        }
        pintar();
    }
    void salir(CCObject*) { keyBackClicked(); }
    void keyBackClicked() override;
};

// ---------- MUNDO PAN ----------
class MundoPan : public CCLayer {
public:
    bool init() override {
        if (!CCLayer::init()) return false;
        fondo(this, {230, 140, 40});
        this->setKeypadEnabled(true);
        auto win = CCDirector::get()->getWinSize();
        CCPoint c = ccp(win.width / 2, win.height / 2);
        texto(this, fmt::format("---- {} Pan Points ----", puntos()), c + ccp(0.f, 135.f), .6f, "goldFont.fnt");
        auto pan = dibujarPan();
        pan->setScale(1.8f);
        pan->setPosition(c + ccp(0.f, 75.f));
        this->addChild(pan);

        auto menu = CCMenu::create();
        menu->setPosition(c);
        this->addChild(menu);
        auto poner = [&](CCNode* sprite, SEL_MenuHandler f, CCPoint pos) {
            auto b = CCMenuItemSpriteExtra::create(sprite, this, f);
            b->setPosition(pos);
            menu->addChild(b);
        };
        poner(boton("Quests", "GJ_button_01.png"), menu_selector(MundoPan::misiones), {0.f, 10.f});
        poner(boton("Shop", "GJ_button_04.png"), menu_selector(MundoPan::tienda), {0.f, -35.f});
        if (tiene("juegos") && activo("juegos"))
            poner(boton("Minigames", "GJ_button_02.png"), menu_selector(MundoPan::juegos), {0.f, -80.f});
        if (activo("susto"))
            poner(iconoPan(true), menu_selector(MundoPan::susto), {-win.width / 2 + 40.f, -win.height / 2 + 40.f});
        poner(CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png"), menu_selector(MundoPan::salir),
              {-win.width / 2 + 30.f, win.height / 2 - 30.f});
        return true;
    }
    void misiones(CCObject*) { abrir<Misiones>(); }
    void tienda(CCObject*) { irA<Tienda>(); }
    void juegos(CCObject*) { abrir<Juegos>(); }
    void susto(CCObject*) {
        g_grief = true;
        auto s = GJSearchObject::create(SearchType::Search, "grief");
        CCDirector::get()->replaceScene(CCTransitionFade::create(.4f, LevelBrowserLayer::scene(s)));
    }
    void salir(CCObject*) { keyBackClicked(); }
    void keyBackClicked() override {
        CCDirector::get()->replaceScene(CCTransitionFade::create(.4f, MenuLayer::scene(false)));
    }
};

void Tienda::keyBackClicked() {
    GameManager::sharedState()->playMenuMusic();
    irA<MundoPan>();
}

// ---------- LLUVIA ----------
class Lluvia : public CCNode {
    float m_t = 0.f;
public:
    static Lluvia* create() {
        auto r = new Lluvia();
        r->init();
        r->autorelease();
        r->scheduleUpdate();
        return r;
    }
    void update(float dt) override {
        m_t += dt;
        if (m_t < .25f || !activo("lluvia")) return;
        m_t = 0.f;
        auto win = CCDirector::get()->getWinSize();
        auto p = dibujarPan();
        p->setScale(.35f);
        p->setPosition({static_cast<float>(entero(0, static_cast<int>(win.width))), win.height + 15.f});
        this->addChild(p);
        p->runAction(CCSequence::create(
            CCMoveBy::create(2.5f, {0.f, -win.height - 30.f}),
            CCRemoveSelf::create(), nullptr));
    }
};

// ---------- HOOKS ----------
class $modify(PanMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        g_grief = false;
        auto win = CCDirector::get()->getWinSize();
        if (!OverlayManager::get()->getChildByID("lluvia"_spr)) {
            auto l = Lluvia::create();
            l->setID("lluvia"_spr);
            OverlayManager::get()->addChild(l);
        }
        if (activo("fondo")) {
            for (int i = 0; i < 40; i++) {
                auto p = dibujarPan();
                p->setPosition({(i % 8) * win.width / 7.f, (i / 8) * win.height / 4.f});
                if (auto bg = this->getChildByID("main-menu-bg")) bg->addChild(p, 100);
            }
        }
        if (activo("titulo")) {
            auto p = dibujarPan();
            p->setScale(.8f);
            p->setPosition({win.width / 2, win.height - 18.f});
            this->addChild(p, 20);
        }
        if (activo("botones")) {
            for (auto id : {"main-menu", "bottom-menu"}) {
                auto menu = this->getChildByID(id);
                if (!menu) continue;
                for (auto b : CCArrayExt<CCNode*>(menu->getChildren())) {
                    auto p = dibujarPan();
                    p->setScale(.5f);
                    p->setPosition(ccp(b->getContentSize().width, b->getContentSize().height));
                    b->addChild(p, 10);
                }
            }
        }
        if (auto menu = this->getChildByID("bottom-menu")) {
            auto b = CCMenuItemSpriteExtra::create(iconoPan(), this, menu_selector(PanMenu::onPan));
            b->setID("mundo-pan"_spr);
            menu->addChild(b);
            menu->updateLayout();
        }
        return true;
    }
    void onPan(CCObject*) { irA<MundoPan>(); }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        if (activo("icono") && m_player1) {
            auto p = dibujarPan();
            p->setScale(.55f);
            p->setPosition(m_player1->getContentSize() / 2);
            m_player1->addChild(p, 100);
        }
        return true;
    }
};

class $modify(LevelBrowserLayer) {
    void loadLevelsFinished(CCArray* levels, char const* key, int type) {
        LevelBrowserLayer::loadLevelsFinished(levels, key, type);
        if (!g_grief || !levels) return;
        g_grief = false;
        GJGameLevel* mejor = nullptr;
        for (auto nivel : CCArrayExt<GJGameLevel*>(levels)) {
            std::string n = nivel->m_levelName;
            std::transform(n.begin(), n.end(), n.begin(), ::tolower);
            if (n == "grief" && (!mejor || nivel->m_downloads > mejor->m_downloads)) mejor = nivel;
        }
        if (!mejor) return;
        queueInMainThread([ref = Ref<GJGameLevel>(mejor)] {
            CCDirector::get()->replaceScene(CCTransitionFade::create(.4f, LevelInfoLayer::scene(ref, false)));
        });
    }
};
