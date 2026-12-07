// Runs on the original UI thread just before a menu opens.
// The caller is enabled only in a verified, isolated IW5SP image.
using U32 = unsigned int;
using Byte = unsigned char;

namespace {
constexpr U32 originalCount = 81;
constexpr U32 firstButton = 16;
constexpr U32 itemsPerRow = 4;
constexpr U32 splitRow = 3;
constexpr U32 insertAt = firstButton + splitRow * itemsPerRow;
constexpr U32 lastButtonEnd = 52;
constexpr U32 separator = 15;
constexpr U32 menuItemCount = 0xA8;
constexpr U32 menuItems = 0xAC;
constexpr U32 menuSize = 0xB0;
constexpr U32 menuDataSize = 0xD0;
constexpr U32 menuOnOpen = 0x18;
constexpr U32 menuOnRequestClose = 0x1C;
constexpr U32 menuOnClose = 0x20;
constexpr U32 menuOnEscape = 0x24;
constexpr U32 menuKeyHandlers = 0x2C;
constexpr U32 contextAddress = 0x1C00458;
constexpr U32 menuList = 0x38;
constexpr U32 menuListCount = 0xA38;
constexpr U32 menuStack = 0xA3C;
constexpr U32 menuStackCount = 0xA7C;
constexpr U32 itemSize = 0x180;
constexpr U32 itemRectY = 0x08;
constexpr U32 itemClientRectY = 0x1C;
constexpr U32 itemType = 0xB8;
constexpr U32 itemParent = 0xEC;
constexpr U32 itemAction = 0x100;
constexpr U32 itemFocus = 0x108;
constexpr U32 itemFloatCount = 0x13C;
constexpr U32 itemFloats = 0x140;
constexpr U32 itemVisibleExpression = 0x144;
constexpr U32 itemTextExpression = 0x14C;
constexpr U32 itemMaterialExpression = 0x150;
constexpr U32 itemMaterial = 0xA0;
constexpr U32 itemTextAlignment = 0xC8;
constexpr U32 textPanelHeading = 9;
constexpr U32 textPanelFirstButton = 10;
constexpr U32 textPanelFirstLabel = 11;
constexpr U32 textPanelSecondButton = 12;
constexpr U32 statementSize = 0x50;

struct Token {
    U32 kind;
    U32 type;
    U32 data;
};

struct Statement {
    U32 count;
    const Token* tokens;
};

struct FloatExpression {
    U32 field;
    const Statement* statement;
};

struct Rect {
    float x, y, width, height;
    Byte horizontal, vertical;
};
static_assert(sizeof(Rect) == 0x14);

struct Handler {
    const void* data;
    U32 type;
};

struct HandlerSet {
    U32 count;
    const Handler* const* handlers;
};

struct LocalAssignment {
    const char* name;
    const Statement* value;
};

struct PadState {
    U32 packet;
    unsigned short buttons;
    Byte leftTrigger;
    Byte rightTrigger;
    short leftX, leftY, rightX, rightY;
};
static_assert(sizeof(PadState) == 16);

using Module = void*;
using GetPadState = U32 (__attribute__((stdcall)) *)(U32, PadState*);
using GetKeyState = short (__attribute__((stdcall)) *)(int);
using GetWindowProcess = U32 (__attribute__((stdcall)) *)(void*, U32*);

struct GuestDisplay {
    Byte* menu;
    Byte** waitingItems;
    Byte** joinedItems;
    U32 waitingCount;
    U32 joinedCount;
    Token* hostActionLabel;
    Token* guestStatus;
};

struct MenuStorage {
    U32 status;
    U32 opens;
    const Byte* activeMenu;
    Byte* arenaEnd;
    U32 profileOpens;
    U32 joinOpens;
    U32 lobbyOpens;
    U32 nativeSaveCount;
    U32 padPolls;
    U32 connectedMask;
    U32 joinedPad; // XInput index + 1, zero before a deliberate press.
    U32 lastPoll;
    U32 pressedMask;
    U32 sampledMask;
    U32 xinputChecked;
    GetPadState getPadState;
    Byte* profile;
    Byte* join;
    Byte* lobby;
    const HandlerSet* continueToLobby;
    Byte* joinContinue;
    GuestDisplay joinGuest;
    GuestDisplay lobbyGuest;
    Byte* lobbyContinue;
    const HandlerSet* chooseOperation;
    Byte* modes;
    Byte* survival;
    Byte* missions;
    Byte* survivalSetup;
    Byte* missionSetup;
    bool returningFromJoin;
    bool profilePending;
    U32 backPressedMask;
    GetKeyState getKeyState;
    GetWindowProcess getWindowProcess;
    U32 keyStateMask;
    const Byte* items[originalCount + itemsPerRow];
    alignas(4) Byte arena[0x3FFE0];
};
static_assert(sizeof(MenuStorage) <= 0x40200);

constexpr char newButtonName[] = "SPECOPS_BUTTON_LIST_SPLIT";
constexpr char soloButtonName[] = "SPECOPS_BUTTON_LIST_2";
constexpr char newLabel[] = "PANTALLA DIVIDIDA";
constexpr char currentRow[] = "ui_buttonNavGroupCurrent";
constexpr char selection[] = "ui_swf_selection";
constexpr char actionScript[] =
    "\"play\" \"mouse_click\" ; "
    "\"setdvar\" \"solo_play\" 0 ; "
    "\"setdvar\" \"ui_online_coop\" 0 ; "
    "\"close\" \"main_specops\" ; \"close\" \"main_selection\" ; "
    "\"open\" \"mw3_so_join\" ; ";
constexpr char closeSelf[] = "\"close\" \"self\" ; ";
constexpr char openTextPanel[] =
    "\"play\" \"tabs_slide\" ; \"lerp\" x \"from\" - \"460\" \"to\" 0 \"over\" \"0.05\" ; "
    "\"focusfirst\" ; ";
constexpr char cancelProfile[] =
    "\"close\" \"self\" ; \"close\" \"main_specops\" ; "
    "\"setGameMode\" \"none\" ; \"setdvar\" \"requirestats\" 0 ; \"open\" \"main_selection\" ; ";
constexpr char openLobby[] =
    "\"play\" \"mouse_click\" ; \"close\" \"mw3_so_join\" ; \"open\" \"mw3_so_lobby\" ; ";
constexpr char openModes[] =
    "\"play\" \"mouse_click\" ; \"close\" \"mw3_so_lobby\" ; \"open\" \"mw3_so_modes\" ; ";
constexpr char openSurvival[] =
    "\"play\" \"mouse_click\" ; \"close\" \"mw3_so_modes\" ; \"open\" \"mw3_so_survival\" ; ";
constexpr char openMissions[] =
    "\"play\" \"mouse_click\" ; \"close\" \"mw3_so_modes\" ; \"open\" \"mw3_so_missions\" ; ";
constexpr char returnToJoin[] = "\"close\" \"self\" ; \"open\" \"mw3_so_join\" ; ";
constexpr char returnToLobby[] = "\"close\" \"self\" ; \"open\" \"mw3_so_lobby\" ; ";
constexpr char returnToModes[] = "\"close\" \"self\" ; \"open\" \"mw3_so_modes\" ; ";
constexpr char returnToSurvival[] = "\"close\" \"self\" ; \"open\" \"mw3_so_survival\" ; ";
constexpr char returnToMissions[] = "\"close\" \"self\" ; \"open\" \"mw3_so_missions\" ; ";
constexpr char openDifficultyP1[] = "\"play\" \"mouse_click\" ; \"open\" \"popmenu_specialops_splitscreen_difficulty_p1\" ; ";
constexpr char openDifficultyP2[] = "\"play\" \"mouse_click\" ; \"open\" \"popmenu_specialops_splitscreen_difficulty_p2\" ; ";
constexpr char launchSurvival[] =
    "\"play\" \"mouse_click\" ; "
    "\"setdvar\" \"solo_play\" 0 ; \"setdvar\" \"ui_online_coop\" 0 ; "
    "\"setdvar\" \"specialops\" 1 ; \"setdvar\" \"so_survival\" 1 ; "
    "\"close\" \"self\" ; \"exec\" \"devmap dvarstring(ui_load_so_level)\" ; ";
constexpr U32 keyboardSeat = 5;
constexpr char returnFromJoin[] = "\"close\" \"self\" ; \"open\" \"main_specops\" ; ";
constexpr char waitingPad[] = "CONECTA MANDO O PULSA TAB (TECLADO)";
constexpr char pressToJoin[] = "PULSA A/START (MANDO) O TAB (TECLADO)";
constexpr char keyboardCardLabel[] = "TECLADO / SESION TEMPORAL";
constexpr char joinedCardLabels[4][30] = {
    "MANDO 1 / SESION TEMPORAL", "MANDO 2 / SESION TEMPORAL",
    "MANDO 3 / SESION TEMPORAL", "MANDO 4 / SESION TEMPORAL",
};

template<class T>
T& field(Byte* address, U32 offset) {
    return *reinterpret_cast<T*>(address + offset);
}

template<class T>
const T& field(const Byte* address, U32 offset) {
    return *reinterpret_cast<const T*>(address + offset);
}

bool textEquals(const char* value, const char* expected) {
    if (!value) return false;
    while (*expected) {
        if (*value++ != *expected++) return false;
    }
    return *value == 0;
}

bool startsWith(const char* value, const char* prefix) {
    if (!value) return false;
    while (*prefix) {
        if (*value++ != *prefix++) return false;
    }
    return true;
}

void copyBytes(Byte* target, const Byte* source, U32 size) {
    for (U32 i = 0; i < size; ++i) target[i] = source[i];
}

template<class T>
T* reserve(MenuStorage& storage, U32 size = sizeof(T)) {
    const U32 alignedSize = (size + 3) & ~3u;
    if (alignedSize > static_cast<U32>(storage.arena + sizeof(storage.arena) - storage.arenaEnd)) {
        return nullptr;
    }
    auto* result = reinterpret_cast<T*>(storage.arenaEnd);
    storage.arenaEnd += alignedSize;
    return result;
}

Statement* copyStatement(MenuStorage& storage, const Statement* source) {
    if (!source || !source->tokens || !source->count || source->count > 64) return nullptr;
    auto* clone = reserve<Statement>(storage, statementSize);
    auto* tokens = reserve<Token>(storage, source->count * sizeof(Token));
    if (!clone || !tokens) return nullptr;
    copyBytes(reinterpret_cast<Byte*>(clone), reinterpret_cast<const Byte*>(source), statementSize);
    copyBytes(reinterpret_cast<Byte*>(tokens), reinterpret_cast<const Byte*>(source->tokens),
              source->count * sizeof(Token));
    clone->tokens = tokens;
    return clone;
}

bool moveDown(MenuStorage& storage, Byte* item, U32 oldRow) {
    const U32 count = field<U32>(item, itemFloatCount);
    const auto* source = field<const FloatExpression*>(item, itemFloats);
    if (!source || !count || count > 8) return false;
    auto* expressions = reserve<FloatExpression>(storage, count * sizeof(FloatExpression));
    if (!expressions) return false;
    U32 matches = 0;
    for (U32 i = 0; i < count; ++i) {
        expressions[i] = source[i];
        if (source[i].field != 1) continue;
        auto* y = copyStatement(storage, source[i].statement);
        if (!y || (y->count != 36 && y->count != 40)) return false;
        const U32 rowToken = y->count == 36 ? 24 : 26;
        auto* tokens = const_cast<Token*>(y->tokens);
        if (tokens[rowToken].kind != 1 || tokens[rowToken].type != 0 ||
                tokens[rowToken].data != oldRow || tokens[rowToken - 1].type != 2 ||
                tokens[rowToken - 2].data != 20) {
            return false;
        }
        tokens[rowToken].data = oldRow + 1;
        expressions[i].statement = y;
        ++matches;
    }
    if (matches != 1) return false;
    field<const FloatExpression*>(item, itemFloats) = expressions;
    field<float>(item, itemRectY) += 20.0f;
    field<float>(item, itemClientRectY) += 20.0f;
    return true;
}

bool updateFocus(MenuStorage& storage, Byte* item, U32 oldRow, bool splitButton = false) {
    const auto* original = field<const HandlerSet*>(item, itemFocus);
    if (!original || !original->handlers || original->count > 32) return false;
    auto* copy = reserve<HandlerSet>(storage);
    auto** pointers = reserve<const Handler*>(storage, original->count * sizeof(Handler*));
    if (!copy || !pointers) return false;
    bool hasRow = false;
    bool hasSelection = false;
    for (U32 i = 0; i < original->count; ++i) {
        const Handler* handler = original->handlers[i];
        pointers[i] = handler;
        if (!handler || (handler->type != 4 && handler->type != 6)) continue;
        const auto* assignment = static_cast<const LocalAssignment*>(handler->data);
        if (!assignment) continue;
        const bool isRow = handler->type == 4 && textEquals(assignment->name, currentRow);
        const bool isSelection = splitButton && handler->type == 6 && textEquals(assignment->name, selection);
        if (!isRow && !isSelection) continue;
        auto* value = copyStatement(storage, assignment->value);
        if (!value || value->count != 1 || value->tokens[0].kind != 1) return false;
        auto& token = *const_cast<Token*>(value->tokens);
        if (isRow) {
            if (token.type != 0 || token.data != oldRow) return false;
            token.data = oldRow + 1;
            hasRow = true;
        } else {
            if (token.type != 2 || !textEquals(reinterpret_cast<const char*>(token.data), soloButtonName)) {
                return false;
            }
            token.data = reinterpret_cast<U32>(newButtonName);
            hasSelection = true;
        }
        auto* replacement = reserve<LocalAssignment>(storage);
        auto* entry = reserve<Handler>(storage);
        if (!replacement || !entry) return false;
        *replacement = {assignment->name, value};
        *entry = {replacement, handler->type};
        pointers[i] = entry;
    }
    if (!hasRow || (splitButton && !hasSelection)) return false;
    *copy = {original->count, pointers};
    field<const HandlerSet*>(item, itemFocus) = copy;
    return true;
}

bool bindSplitIcon(MenuStorage& storage, Byte* item) {
    auto* expression = copyStatement(storage, field<const Statement*>(item, itemVisibleExpression));
    if (!expression) return false;
    auto* tokens = const_cast<Token*>(expression->tokens);
    U32 matches = 0;
    for (U32 i = 0; i < expression->count; ++i) {
        if (tokens[i].kind == 1 && tokens[i].type == 2 &&
                textEquals(reinterpret_cast<const char*>(tokens[i].data), soloButtonName)) {
            tokens[i].data = reinterpret_cast<U32>(newButtonName);
            ++matches;
        }
    }
    if (matches != 1) return false;
    field<const Statement*>(item, itemVisibleExpression) = expression;
    return true;
}

const HandlerSet* appendScript(MenuStorage& storage, const char* script,
                               const HandlerSet* previous = nullptr) {
    const U32 count = previous ? previous->count : 0;
    if (count > 32 || (count && !previous->handlers)) return nullptr;
    auto* action = reserve<Handler>(storage);
    auto** handlers = reserve<const Handler*>(storage, (count + 1) * sizeof(Handler*));
    auto* set = reserve<HandlerSet>(storage);
    if (!action || !handlers || !set) return nullptr;
    for (U32 i = 0; i < count; ++i) handlers[i] = previous->handlers[i];
    *action = {script, 0};
    handlers[count] = action;
    *set = {count + 1, handlers};
    return set;
}

Token* setLabel(MenuStorage& storage, Byte* item, const char* value, U32 expressionOffset = itemTextExpression) {
    auto* label = copyStatement(storage, field<const Statement*>(item, expressionOffset));
    if (!label || label->count != 2 || label->tokens[1].kind != 1 || label->tokens[1].type != 2) {
        return nullptr;
    }
    auto* token = const_cast<Token*>(label->tokens) + 1;
    token->data = reinterpret_cast<U32>(value);
    field<const Statement*>(item, expressionOffset) = label;
    return token;
}

Byte* cloneModePanel(MenuStorage& storage, const Byte* source,
                     const HandlerSet* firstAction, const HandlerSet* secondAction,
                     const HandlerSet* escape, const Byte* const* rootItems) {
    if (!source || field<U32>(source, menuItemCount) != 24) return nullptr;
    const auto* sourceData = field<const Byte*>(source, 0);
    const auto* sourceItems = field<const Byte* const*>(source, menuItems);
    if (!sourceData || !sourceItems || !sourceItems[5] || !sourceItems[7]) return nullptr;
    const char* firstName = field<const char*>(sourceItems[5], 0);
    const char* secondName = field<const char*>(sourceItems[7], 0);
    if ((!textEquals(firstName, "Survival") && !textEquals(firstName, "Supervivencia")) ||
            (!textEquals(secondName, "Mision") && !textEquals(secondName, "Mission"))) return nullptr;
    auto* menu = reserve<Byte>(storage, menuSize);
    auto* data = reserve<Byte>(storage, menuDataSize);
    auto** items = reserve<Byte*>(storage, 28 * sizeof(Byte*));
    if (!menu || !data || !items || !firstAction || !secondAction || !escape) return nullptr;
    copyBytes(menu, source, menuSize);
    copyBytes(data, sourceData, menuDataSize);
    field<const char*>(menu, 4) = "mw3_so_modes";
    field<Byte*>(menu, 0) = data;
    field<Byte**>(menu, menuItems) = items;
    field<U32>(data, 0) = 1;
    field<const HandlerSet*>(data, menuOnEscape) = escape;
    U32 count = 0;
    for (U32 i = 0; i < 4; ++i) {
        auto* background = reserve<Byte>(storage, itemSize);
        if (!background) return nullptr;
        copyBytes(background, rootItems[i], itemSize);
        field<Byte*>(background, itemParent) = menu;
        items[count++] = background;
    }
    for (U32 i = 0; i < 24; ++i) {
        // Drop the third mode and its alternate navigation hints.
        if (i == 9 || i == 10 || i == 19 || i == 22) continue;
        if (!sourceItems[i]) return nullptr;
        auto* item = reserve<Byte>(storage, itemSize);
        if (!item) return nullptr;
        copyBytes(item, sourceItems[i], itemSize);
        field<Byte*>(item, itemParent) = menu;
        if (i == 5) field<const HandlerSet*>(item, itemAction) = firstAction;
        if (i == 7) field<const HandlerSet*>(item, itemAction) = secondAction;
        items[count++] = item;
    }
    field<U32>(menu, menuItemCount) = count;
    return menu;
}

Byte* cloneTextPanel(MenuStorage& storage, const Byte* source, const char* name,
                     const char* heading, const char* first, const char* second,
                     const HandlerSet* firstAction, const HandlerSet* secondAction,
                     const HandlerSet* escape) {
    if (!source || field<U32>(source, menuItemCount) != 23 || !escape) return nullptr;
    const auto* sourceData = field<const Byte*>(source, 0);
    const auto* sourceItems = field<const Byte* const*>(source, menuItems);
    if (!sourceData || !sourceItems || !sourceItems[textPanelFirstButton] ||
            !textEquals(field<const char*>(sourceItems[textPanelFirstButton], 0),
                        "popmenu_specialops_difficulty_0")) return nullptr;
    auto* menu = reserve<Byte>(storage, menuSize);
    auto* data = reserve<Byte>(storage, menuDataSize);
    auto** items = reserve<Byte*>(storage, 23 * sizeof(Byte*));
    if (!menu || !data || !items) return nullptr;
    copyBytes(menu, source, menuSize);
    copyBytes(data, sourceData, menuDataSize);
    field<const char*>(menu, 4) = name;
    field<Byte*>(menu, 0) = data;
    field<Byte**>(menu, menuItems) = items;
    const auto* sourceOpen = field<const HandlerSet*>(sourceData, menuOnOpen);
    if (!sourceOpen || sourceOpen->count > 32 || !sourceOpen->handlers) return nullptr;
    // The stock difficulty dialog may start a map from onOpen. Import only its
    // layout variables and give every text panel its own opening event.
    auto** layout = reserve<const Handler*>(storage, sourceOpen->count * sizeof(Handler*));
    if (!layout) return nullptr;
    U32 layoutCount = 0;
    for (U32 i = 0; i < sourceOpen->count; ++i) {
        const auto* handler = sourceOpen->handlers[i];
        if (handler && handler->type >= 3 && handler->type <= 6) layout[layoutCount++] = handler;
    }
    const HandlerSet layoutHandlers{layoutCount, layout};
    const auto* safeOpen = appendScript(storage, openTextPanel, &layoutHandlers);
    if (!safeOpen) return nullptr;
    field<const HandlerSet*>(data, menuOnOpen) = safeOpen;
    field<const HandlerSet*>(data, menuOnRequestClose) = nullptr;
    field<const HandlerSet*>(data, menuOnEscape) = escape;
    field<const void*>(data, menuKeyHandlers) = nullptr;
    U32 count = 0;
    for (U32 i = 0; i < 23; ++i) {
        // Everything after the second label belongs to difficulty: the third
        // option, difficulty description and the six star icons.
        if (i >= 14) break;
        if (!sourceItems[i]) return nullptr;
        auto* item = reserve<Byte>(storage, itemSize);
        if (!item) return nullptr;
        copyBytes(item, sourceItems[i], itemSize);
        field<Byte*>(item, itemParent) = menu;
        if (i == textPanelHeading && !setLabel(storage, item, heading)) return nullptr;
        if (i == textPanelFirstButton) field<const HandlerSet*>(item, itemAction) = firstAction;
        if (i == textPanelFirstLabel && !setLabel(storage, item, first)) return nullptr;
        if (i == textPanelSecondButton) field<const HandlerSet*>(item, itemAction) = secondAction;
        if (i == 13 && !setLabel(storage, item, second)) return nullptr;
        items[count++] = item;
    }
    field<U32>(menu, menuItemCount) = count;
    return menu;
}

void placeItem(Byte* item, const Rect& rect) {
    field<Rect>(item, 4) = rect;
    field<Rect>(item, 0x18) = rect;
    field<U32>(item, itemFloatCount) = 0;
    field<const Statement*>(item, itemVisibleExpression) = nullptr;
}

Byte* placeVisual(MenuStorage& storage, Byte* menu, const Byte* source, const Rect& rect) {
    auto* item = reserve<Byte>(storage, itemSize);
    if (!item) return nullptr;
    copyBytes(item, source, itemSize);
    placeItem(item, rect);
    field<Byte*>(item, itemParent) = menu;
    field<U32>(item, 0x48) |= 4;
    return item;
}

Byte* signInRule(MenuStorage& storage, Byte* menu, const Byte* source, const Rect& rect, float opacity) {
    auto* item = placeVisual(storage, menu, source, rect);
    if (!item) return nullptr;
    field<float>(item, 0x50) = 0.70f;
    field<float>(item, 0x54) = 0.76f;
    field<float>(item, 0x58) = 0.71f;
    field<float>(item, 0x5C) = opacity;
    return item;
}

Byte* signInLabel(MenuStorage& storage, Byte* menu, const Byte* source, const Rect& rect,
                  const char* label, float scale) {
    auto* item = placeVisual(storage, menu, source, rect);
    if (!item) return nullptr;
    field<float>(item, 0xD4) = scale;
    return setLabel(storage, item, label) ? item : nullptr;
}

struct CardPart {
    U32 barracksItem;
    U32 localProfileItem;
    U32 expressionOffset;
    float x, y;
};

// Barracks calculates rect.x/rect.y only while open. Keep the offsets relative
// to the card border here, independent of whether Barracks has been painted.
constexpr CardPart cardParts[] = {
    {103, 0, 0, 0.0f, 0.0f},
    {104, 0, 0, 1.33f, 1.33f},
    {105, 60, itemMaterialExpression, 2.53f, 2.57f},
    {106, 61, itemMaterialExpression, 33.9f, -4.1f},
    {110, 65, itemTextExpression, 33.9f, -4.1f},
    {111, 66, itemTextExpression, 40.0f, 21.5f},
    {117, 72, itemMaterialExpression, 192.0f, 18.9f},
    {118, 73, itemTextExpression, 212.0f, 19.17f},
};

bool appendProfileCard(MenuStorage& storage, Byte* menu, Byte** items, U32& count,
                       const Byte* const* barracks, const Byte* const* rootItems,
                       float left, float top, bool guest, const Byte* labelTemplate) {
    for (const auto& part : cardParts) {
        const auto* source = barracks[part.barracksItem];
        if (!source) return false;
        if (guest && (part.barracksItem == 110 || part.barracksItem >= 117)) continue;
        Rect rect = field<Rect>(source, 4);
        rect.x = left + part.x;
        rect.y = top + part.y;
        rect.horizontal = 2;
        rect.vertical = 2;
        auto* item = placeVisual(storage, menu, source, rect);
        if (!item) return false;

        if (guest && part.expressionOffset) {
            if (part.barracksItem == 111) {
                field<const Statement*>(item, itemTextExpression) =
                    field<const Statement*>(labelTemplate, itemTextExpression);
                if (!setLabel(storage, item, "INVITADO LOCAL")) return false;
            } else {
                // Dynamic material fields are resolved by the renderer on first use.
                constexpr U32 literalMaterialItem = 74; // Stock XP icon expression.
                const bool emblem = part.barracksItem == 105;
                field<const Byte*>(item, itemMaterial) = nullptr;
                field<const Statement*>(item, itemMaterialExpression) =
                    field<const Statement*>(rootItems[literalMaterialItem], itemMaterialExpression);
                if (!setLabel(storage, item, emblem ? "cardicon_default" : "iw5_cardtitle_camo_classic",
                              itemMaterialExpression)) return false;
            }
        } else if (part.expressionOffset) {
            const auto* localItem = rootItems[part.localProfileItem];
            const auto* expression = field<const Statement*>(localItem, part.expressionOffset);
            if (!expression) return false;
            field<const Statement*>(item, part.expressionOffset) = expression;
            if (part.barracksItem == 106 || part.barracksItem == 110) {
                // Carry the title's tint and text style across without its position expressions.
                const U32 size = field<U32>(localItem, itemFloatCount);
                const auto* floats = field<const FloatExpression*>(localItem, itemFloats);
                if (size != 6 || !floats || floats[0].field != 0 || floats[1].field != 1) return false;
                field<U32>(item, itemFloatCount) = size - 2;
                field<const FloatExpression*>(item, itemFloats) = floats + 2;
            }
        }
        items[count++] = item;
    }
    return true;
}

GuestDisplay arrangeSignIn(MenuStorage& storage, Byte* menu, const Byte* const* rootItems,
                           const Byte* barracks, bool savedProfile, bool lobby) {
    if (!barracks || field<U32>(barracks, menuItemCount) != 139) return {};
    const auto* cardItems = field<const Byte* const*>(barracks, menuItems);
    if (!cardItems || !cardItems[18] || !cardItems[104]) return {};
    const auto* rule = field<const Byte*>(cardItems[18], itemMaterial);
    if (!rule || !textEquals(field<const char*>(rule, 0), "navbar_tick")) return {};
    const auto* scanlines = field<const Byte*>(cardItems[104], itemMaterial);
    if (!scanlines || !textEquals(field<const char*>(scanlines, 0), "playercard_scanlines_512")) return {};
    auto* data = field<Byte*>(menu, 0);
    auto** items = field<Byte**>(menu, menuItems);
    for (U32 i = 0; i < 4; ++i) {
        copyBytes(items[i], rootItems[i], itemSize);
        field<Byte*>(items[i], itemParent) = menu;
    }
    field<U32>(data, 0) = 1;
    field<Rect>(menu, 8) = {0, 0, 640, 480, 0, 0};
    field<U32>(menu, 0x48) &= ~0x07000000u;
    for (U32 offset = 0x4C; offset <= 0x58; offset += 4) {
        field<const Statement*>(data, offset) = nullptr;
    }

    auto* heading = items[textPanelHeading];
    auto* hostAction = items[textPanelFirstLabel];
    placeItem(heading, {-250, -184, 500, 27, 2, 2});
    field<U32>(heading, itemTextAlignment) = 9;
    if (!setLabel(storage, heading, lobby ? "SALA DE PANTALLA DIVIDIDA" : "REGISTRO DE PANTALLA DIVIDIDA")) return {};

    constexpr float cardLeft = -120.0f;
    constexpr float firstCardTop = -113.0f;
    constexpr float secondCardTop = 43.0f;
    constexpr U32 itemCapacity = 36;
    auto** waiting = reserve<Byte*>(storage, itemCapacity * sizeof(Byte*));
    auto** joined = reserve<Byte*>(storage, itemCapacity * sizeof(Byte*));
    if (!waiting || !joined) return {};
    for (U32 i = 0; i < 14; ++i) waiting[i] = items[i];
    items = waiting;
    items[4] = signInLabel(storage, menu, hostAction, {cardLeft, -135, 240, 17, 2, 2}, "JUGADOR 1", 0.29f);
    items[5] = signInLabel(storage, menu, hostAction, {cardLeft, -69, 240, 17, 2, 2},
                           savedProfile ? "PERFIL GUARDADO / TECLADO Y RATON" : "PERFIL DE PC / TECLADO Y RATON", 0.27f);
    // Moving the right half back toward the center mirrors the stock alpha gradient.
    items[6] = signInRule(storage, menu, cardItems[18], {-218, 0, 218, 0.55f, 2, 2}, 0.48f);
    items[7] = signInLabel(storage, menu, hostAction, {cardLeft, 91, 240, 18, 2, 2},
                           lobby ? "MANDO DESCONECTADO" : waitingPad, 0.27f);
    items[8] = signInRule(storage, menu, cardItems[18], {218, 0, -218, 0.55f, 2, 2}, 0.48f);
    if (!items[4] || !items[5] || !items[6] || !items[7] || !items[8]) return {};
    field<U32>(items[4], itemTextAlignment) = 9;
    field<U32>(items[5], itemTextAlignment) = 9;
    field<U32>(items[7], itemTextAlignment) = 9;

    placeItem(items[textPanelFirstButton], {cardLeft, -48, 240, 19, 2, 2});
    placeItem(hostAction, {cardLeft, -48, 240, 19, 2, 2});
    placeItem(items[textPanelSecondButton], {cardLeft, -27, 240, 18, 2, 2});
    placeItem(items[13], {cardLeft, -27, 240, 18, 2, 2});
    field<U32>(hostAction, itemTextAlignment) = 9;
    field<U32>(items[13], itemTextAlignment) = 9;
    field<float>(hostAction, 0xD4) = 0.31f;
    field<float>(items[13], 0xD4) = 0.29f;

    auto* titleLeft = signInRule(storage, menu, cardItems[18], {-156, -152, 156, 0.55f, 2, 2}, 0.46f);
    auto* titleRight = signInRule(storage, menu, cardItems[18], {156, -152, -156, 0.55f, 2, 2}, 0.46f);
    auto* guestHeading = signInLabel(storage, menu, hostAction, {cardLeft, 21, 240, 17, 2, 2}, "JUGADOR 2", 0.29f);
    auto* guestHint = lobby ? nullptr : signInLabel(storage, menu, hostAction, {cardLeft, 113, 240, 17, 2, 2},
                                                    "A/START O TAB: CONTINUAR  /  B O RETROCESO: SALIR", 0.27f);
    auto* emptySeat = signInLabel(storage, menu, hostAction, {cardLeft, 62, 240, 22, 2, 2},
                                  lobby ? "JUGADOR 2 AUSENTE" : "UNIRSE A LA PARTIDA", 0.31f);
    if (!titleLeft || !titleRight || !guestHeading || (!lobby && !guestHint) || !emptySeat) return {};
    U32 commonCount = 14;
    items[commonCount++] = titleLeft;
    items[commonCount++] = titleRight;
    items[commonCount++] = guestHeading;
    if (!appendProfileCard(storage, menu, items, commonCount, cardItems, rootItems, cardLeft, firstCardTop, false, hostAction)) {
        return {};
    }

    // The engine draws exactly one list. Empty-seat text and guest card
    // cannot coexist, regardless of visibility-expression caching.
    for (U32 i = 0; i < commonCount; ++i) joined[i] = waiting[i];
    U32 joinedCount = commonCount;
    if (guestHint) joined[joinedCount++] = guestHint;
    if (!appendProfileCard(storage, menu, joined, joinedCount, cardItems, rootItems, cardLeft, secondCardTop, true, hostAction)) {
        return {};
    }
    const U32 waitingCount = commonCount + 1;
    waiting[commonCount] = emptySeat;
    field<Byte**>(menu, menuItems) = waiting;
    field<U32>(menu, menuItemCount) = waitingCount;
    return {menu, waiting, joined, waitingCount, joinedCount,
            const_cast<Token*>(field<const Statement*>(hostAction, itemTextExpression)->tokens) + 1,
            const_cast<Token*>(field<const Statement*>(items[7], itemTextExpression)->tokens) + 1};
}

void updateGuestDisplay(const GuestDisplay& display, bool joined, const char* hostLabel, const char* guestLabel) {
    display.hostActionLabel->data = reinterpret_cast<U32>(hostLabel);
    display.guestStatus->data = reinterpret_cast<U32>(guestLabel);
    field<Byte**>(display.menu, menuItems) = joined ? display.joinedItems : display.waitingItems;
    field<U32>(display.menu, menuItemCount) = joined ? display.joinedCount : display.waitingCount;
}

void refreshGuestDisplay(MenuStorage& storage) {
    const bool guestPresent = storage.joinedPad != 0;
    const char* joinedLabel = storage.joinedPad == keyboardSeat ? keyboardCardLabel
        : (storage.joinedPad >= 1 && storage.joinedPad <= 4 ? joinedCardLabels[storage.joinedPad - 1] : nullptr);
    updateGuestDisplay(storage.joinGuest, guestPresent,
                       guestPresent ? "CONTINUAR" : "ESPERANDO AL SEGUNDO JUGADOR",
                       guestPresent ? joinedLabel : storage.connectedMask ? pressToJoin : waitingPad);
    updateGuestDisplay(storage.lobbyGuest, guestPresent,
                       guestPresent ? "ELEGIR OPERACION" : "ESPERANDO AL MANDO DE J2",
                       guestPresent ? joinedLabel : "MANDO DESCONECTADO");
    field<const HandlerSet*>(storage.joinContinue, itemAction) =
        guestPresent ? storage.continueToLobby : nullptr;
    field<const HandlerSet*>(storage.lobbyContinue, itemAction) =
        guestPresent ? storage.chooseOperation : nullptr;
}

struct ConditionalEvent {
    const HandlerSet* handlers;
    const Statement* condition;
};

const char* findLevel(const HandlerSet* action, U32 depth = 0) {
    if (!action || action->count > 32 || !action->handlers || depth > 5) return nullptr;
    constexpr char marker[] = "\"setdvar\" \"ui_load_so_level\" \"";
    for (U32 i = 0; i < action->count; ++i) {
        const Handler* handler = action->handlers[i];
        if (!handler || !handler->data) continue;
        switch (handler->type) {
        case 0:
            for (const char* text = static_cast<const char*>(handler->data); *text; ++text) {
                if (startsWith(text, marker)) return text + sizeof(marker) - 1;
            }
            break;
        case 1:
            if (const auto* name = findLevel(static_cast<const ConditionalEvent*>(handler->data)->handlers, depth + 1)) {
                return name;
            }
            break;
        case 2:
            if (const auto* name = findLevel(static_cast<const HandlerSet*>(handler->data), depth + 1)) {
                return name;
            }
            break;
        }
    }
    return nullptr;
}

char* appendText(char* destination, const char* source) {
    while (*source) *destination++ = *source++;
    return destination;
}

const HandlerSet* selectOperation(MenuStorage& storage, const char* name, bool survival) {
    char level[64];
    U32 length = 0;
    while (length < sizeof(level) - 1) {
        const char c = name[length];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) break;
        level[length++] = c;
    }
    if (length < 4 || name[length] != '"' || !startsWith(level, "so_")) return nullptr;
    level[length] = 0;
    constexpr char setLevel[] = "\"setdvar\" \"ui_load_so_level\" \"";
    constexpr char setMap[] = "\"setdvar\" \"coop_mapName\" \"";
    auto* script = reserve<char>(storage, 384);
    if (!script) return nullptr;
    char* end = appendText(script, "\"play\" \"mouse_click\" ; \"setdvar\" \"solo_play\" 0 ; "
                                  "\"setdvar\" \"specialops\" 1 ; \"setdvar\" \"ui_online_coop\" 0 ; ");
    end = appendText(end, survival ? "\"setdvar\" \"so_survival\" 1 ; " : "\"setdvar\" \"so_survival\" 0 ; ");
    end = appendText(end, setLevel);
    end = appendText(end, level);
    end = appendText(end, "\" ; ");
    end = appendText(end, setMap);
    end = appendText(end, level);
    end = appendText(end, survival
        ? "\" ; \"close\" \"mw3_so_survival\" ; \"open\" \"mw3_so_survival_setup\" ; "
        : "\" ; \"close\" \"mw3_so_missions\" ; \"open\" \"mw3_so_mission_setup\" ; ");
    *end = 0;
    return appendScript(storage, script);
}

Byte* cloneMapPanel(MenuStorage& storage, const Byte* source, const HandlerSet* escape, bool survival) {
    const U32 expected = survival ? 131 : 201;
    if (!source || field<U32>(source, menuItemCount) != expected) return nullptr;
    const auto* sourceData = field<const Byte*>(source, 0);
    const auto* sourceItems = field<const Byte* const*>(source, menuItems);
    if (!sourceData || !sourceItems || !escape) return nullptr;
    auto* menu = reserve<Byte>(storage, menuSize);
    auto* data = reserve<Byte>(storage, menuDataSize);
    auto** items = reserve<Byte*>(storage, expected * sizeof(Byte*));
    if (!menu || !data || !items) return nullptr;
    copyBytes(menu, source, menuSize);
    copyBytes(data, sourceData, menuDataSize);
    field<const char*>(menu, 4) = survival ? "mw3_so_survival" : "mw3_so_missions";
    field<Byte*>(menu, 0) = data;
    field<Byte**>(menu, menuItems) = items;
    field<const HandlerSet*>(data, menuOnEscape) = escape;
    field<const HandlerSet*>(data, menuOnClose) = nullptr;
    field<const void*>(data, menuKeyHandlers) = nullptr;
    // Preserve the map browser's layout and focus initialization. Local previews
    // use its assets without requesting a leaderboard or uploading a card.
    const auto* open = field<const HandlerSet*>(data, menuOnOpen);
    if (!open || !open->handlers || !open->count || open->count > 32) return nullptr;
    auto* localOpen = reserve<HandlerSet>(storage);
    auto** handlers = reserve<const Handler*>(storage, open->count * sizeof(Handler*));
    auto* focus = reserve<Handler>(storage);
    if (!localOpen || !handlers || !focus) return nullptr;
    *focus = {"\"focusfirst\" ; ", 0};
    U32 used = 0;
    for (U32 i = 0; i < open->count; ++i) {
        const Handler* handler = open->handlers[i];
        if (!handler) return nullptr;
        if (handler->type == 1 || handler->type == 2) continue;
        if (handler->type == 0) {
            const auto* command = static_cast<const char*>(handler->data);
            if (startsWith(command, "\"setdvar\" \"gettinglb_mini_lb\"")) continue;
            if (startsWith(command, "\"focusfirst\"")) handler = focus;
        }
        handlers[used++] = handler;
    }
    *localOpen = {used, handlers};
    field<const HandlerSet*>(data, menuOnOpen) = localOpen;

    U32 mapActions = 0;
    for (U32 i = 0; i < expected; ++i) {
        if (!sourceItems[i]) return nullptr;
        auto* row = reserve<Byte>(storage, itemSize);
        if (!row) return nullptr;
        copyBytes(row, sourceItems[i], itemSize);
        field<Byte*>(row, itemParent) = menu;
        const auto* original = field<const HandlerSet*>(row, itemAction);
        if (const auto* level = findLevel(original)) {
            const auto* action = selectOperation(storage, level, survival);
            if (!action) return nullptr;
            field<const HandlerSet*>(row, itemAction) = action;
            ++mapActions;
        } else if (original && i >= (survival ? 105u : 175u) && i != (survival ? 119u : 186u)) {
            // This part of the browser contains online and summary shortcuts.
            field<const HandlerSet*>(row, itemAction) = nullptr;
        }
        items[i] = row;
    }
    return mapActions == (survival ? 16u : 48u) ? menu : nullptr;
}

template<class T>
T api(U32 address) {
    return *reinterpret_cast<T*>(address);
}

struct NativeSaves {
    U32 accounts;
    bool activeOnDisk;
};

NativeSaves findNativeSaves() {
    // The companion _0_0 record and .bak copies are parts of the same account.
    using FindFirst = void* (__attribute__((stdcall)) *)(const char*, void*);
    using FindNext = int (__attribute__((stdcall)) *)(void*, void*);
    using FindClose = int (__attribute__((stdcall)) *)(void*);
    alignas(4) Byte record[320];
    void* search = api<FindFirst>(0x7E2194)("players2\\iw5_md202ef8d_*.stat", record);
    if (reinterpret_cast<U32>(search) == 0xFFFFFFFFu) return {};
    const auto* account = *reinterpret_cast<const Byte* const*>(0x1EFC584);
    const U32 activeLow = account ? field<U32>(account, 0x112) : 0;
    const U32 activeHigh = account ? field<U32>(account, 0x116) : 0;
    NativeSaves result{};
    do {
        const auto* name = reinterpret_cast<const char*>(record + 44);
        constexpr U32 accountStart = sizeof("iw5_md202ef8d_") - 1;
        U32 high = 0;
        U32 low = 0;
        U32 pos = accountStart;
        for (; pos - accountStart < 16; ++pos) {
            const unsigned char digit = name[pos];
            U32 value;
            if (digit >= '0' && digit <= '9') value = digit - '0';
            else if ((digit | 32) >= 'a' && (digit | 32) <= 'f') value = (digit | 32) - 'a' + 10;
            else break;
            high = (high << 4) | (low >> 28);
            low = (low << 4) | value;
        }
        if (pos == accountStart || !textEquals(name + pos, ".stat") ||
                (field<U32>(record, 0) & 0x10) ||
                field<U32>(record, 28) != 0 || field<U32>(record, 32) != 0x2014) continue;
        ++result.accounts;
        if (account && low == activeLow && high == activeHigh) result.activeOnDisk = true;
    } while (api<FindNext>(0x7E2190)(search, record));
    api<FindClose>(0x7E2320)(search);
    return result;
}

GetPadState loadXInput() {
    using GetModule = Module (__attribute__((stdcall)) *)(const wchar_t*);
    using GetAddress = void* (__attribute__((stdcall)) *)(Module, const char*);
    using LoadLibrary = Module (__attribute__((stdcall)) *)(const wchar_t*, void*, U32);
    auto getAddress = api<GetAddress>(0x7E228C);
    const Module kernel = api<GetModule>(0x7E211C)(L"kernel32.dll");
    if (!kernel) return nullptr;
    const auto load = reinterpret_cast<LoadLibrary>(getAddress(kernel, "LoadLibraryExW"));
    if (!load) return nullptr;
    const wchar_t* libraries[] = {L"xinput1_4.dll", L"xinput9_1_0.dll"};
    for (const auto* dll : libraries) {
        const Module module = load(dll, nullptr, 0x800); // LOAD_LIBRARY_SEARCH_SYSTEM32
        if (module) {
            const auto input = reinterpret_cast<GetPadState>(getAddress(module, "XInputGetState"));
            if (input) return input;
        }
    }
    return nullptr;
}

void loadKeyboardApi(MenuStorage& storage) {
    using GetModule = Module (__attribute__((stdcall)) *)(const wchar_t*);
    using GetAddress = void* (__attribute__((stdcall)) *)(Module, const char*);
    const Module user = api<GetModule>(0x7E211C)(L"user32.dll");
    if (!user) return;
    auto getAddress = api<GetAddress>(0x7E228C);
    storage.getKeyState = reinterpret_cast<GetKeyState>(getAddress(user, "GetAsyncKeyState"));
    storage.getWindowProcess = reinterpret_cast<GetWindowProcess>(
        getAddress(user, "GetWindowThreadProcessId"));
}

bool menuHasFocus(const MenuStorage& storage) {
    using GetForeground = void* (__attribute__((stdcall)) *)();
    using GetProcess = U32 (__attribute__((stdcall)) *)();
    U32 owner = 0;
    const void* window = api<GetForeground>(0x7E2364)();
    return window && storage.getWindowProcess && storage.getWindowProcess(const_cast<void*>(window), &owner) &&
           owner == api<GetProcess>(0x7E2280)();
}

bool preparePanels(MenuStorage& storage, Byte* context, Byte* root) {
    const U32 count = field<U32>(context, menuListCount);
    if (count > 632) return false;
    auto** menus = reinterpret_cast<Byte**>(context + menuList);
    const Byte* source = nullptr;
    const Byte* textSource = nullptr;
    const Byte* survivalSource = nullptr;
    const Byte* missionSource = nullptr;
    const Byte* barracks = nullptr;
    for (U32 i = 0; i < count; ++i) {
        if (!menus[i]) continue;
        const auto* name = field<const char*>(menus[i], 4);
        if (textEquals(name, "popup_modechoice_simple")) source = menus[i];
        if (textEquals(name, "popmenu_specialops_difficulty")) textSource = menus[i];
        if (textEquals(name, "popmenu_specops_survival")) survivalSource = menus[i];
        if (textEquals(name, "popmenu_specops_mission")) missionSource = menus[i];
        if (textEquals(name, "specops_barracks")) barracks = menus[i];
    }
    if (!source || !textSource) return false;

    const NativeSaves saves = findNativeSaves();
    storage.nativeSaveCount = saves.accounts;
    const auto* close = appendScript(storage, closeSelf);
    const auto* cancel = appendScript(storage, cancelProfile);
    const auto* leaveJoin = appendScript(storage, returnFromJoin);
    const auto* backToJoin = appendScript(storage, returnToJoin);
    const auto* backToLobby = appendScript(storage, returnToLobby);
    const auto* backToModes = appendScript(storage, returnToModes);
    const auto* backToSurvival = appendScript(storage, returnToSurvival);
    const auto* backToMissions = appendScript(storage, returnToMissions);
    const auto* lobbyAction = appendScript(storage, openLobby);
    const auto* modeAction = appendScript(storage, openModes);
    auto* profile = cloneTextPanel(storage, textSource, "mw3_so_profile", "PERFIL DE OPERACIONES",
                              saves.activeOnDisk ? "USAR EL PERFIL GUARDADO" : "USAR EL PERFIL ACTUAL DE PC",
                              "VOLVER AL MENU PRINCIPAL", close, cancel, cancel);
    auto* join = cloneTextPanel(storage, textSource, "mw3_so_join", "JUGADORES LOCALES",
                           "CONTINUAR", "VOLVER A OPERACIONES", nullptr, leaveJoin, leaveJoin);
    auto* lobby = cloneTextPanel(storage, textSource, "mw3_so_lobby", "SALA LOCAL",
                            "ELEGIR OPERACION", "VOLVER A JUGADORES", modeAction, backToJoin, backToJoin);
    const auto* rootItems = field<const Byte* const*>(root, menuItems);
    const GuestDisplay joinGuest = join ? arrangeSignIn(storage, join, rootItems, barracks, saves.activeOnDisk, false) : GuestDisplay{};
    const GuestDisplay lobbyGuest = lobby ? arrangeSignIn(storage, lobby, rootItems, barracks, saves.activeOnDisk, true) : GuestDisplay{};
    auto* modes = cloneModePanel(storage, source, appendScript(storage, openSurvival),
                                 appendScript(storage, openMissions), backToLobby, rootItems);
    auto* survival = cloneMapPanel(storage, survivalSource, backToModes, true);
    auto* missions = cloneMapPanel(storage, missionSource, backToModes, false);
    const auto* launchAction = appendScript(storage, launchSurvival);
    auto* survivalSetup = cloneTextPanel(storage, textSource, "mw3_so_survival_setup", "OPERACION SELECCIONADA",
                                     "INICIAR OPERACION", "VOLVER AL MAPA", launchAction, backToSurvival, backToSurvival);
    auto* missionSetup = cloneTextPanel(storage, textSource, "mw3_so_mission_setup", "DIFICULTAD LOCAL",
                                    "DIFICULTAD DE J1", "DIFICULTAD DE J2",
                                    appendScript(storage, openDifficultyP1),
                                    appendScript(storage, openDifficultyP2), backToMissions);
    if (!profile || !joinGuest.menu || !lobbyGuest.menu || !modes || !survival || !missions || !survivalSetup ||
            !missionSetup || !lobbyAction || !modeAction || !launchAction) {
        storage.status = !profile ? 0x301 : !joinGuest.menu ? 0x302 : !lobbyGuest.menu ? 0x303 : !modes ? 0x304
            : !survival ? 0x305 : !missions ? 0x306 : 0x307;
        return false;
    }
    Byte* setupPanels[] = {survivalSetup, missionSetup};
    for (auto* setup : setupPanels) {
        auto* background = field<Byte**>(setup, menuItems)[0];
        copyBytes(background, rootItems[0], itemSize);
        field<Byte*>(background, itemParent) = setup;
    }
    auto** joinItems = field<Byte**>(join, menuItems);
    auto** lobbyItems = field<Byte**>(lobby, menuItems);
    storage.joinGuest = joinGuest;
    storage.lobbyGuest = lobbyGuest;
    storage.joinContinue = joinItems[textPanelFirstButton];
    storage.continueToLobby = lobbyAction;
    storage.lobbyContinue = lobbyItems[textPanelFirstButton];
    storage.chooseOperation = modeAction;
    storage.profile = profile;
    storage.join = join;
    storage.lobby = lobby;
    storage.modes = modes;
    storage.survival = survival;
    storage.missions = missions;
    storage.survivalSetup = survivalSetup;
    storage.missionSetup = missionSetup;
    menus[count] = profile;
    menus[count + 1] = join;
    menus[count + 2] = lobby;
    menus[count + 3] = modes;
    menus[count + 4] = survival;
    menus[count + 5] = missions;
    menus[count + 6] = survivalSetup;
    menus[count + 7] = missionSetup;
    field<U32>(context, menuListCount) = count + 8;
    refreshGuestDisplay(storage);
    return true;
}

// Return the same slot until it disconnects. A new slot must be sampled before
// it can join, so a button held at connection time cannot take the seat.
constexpr U32 admitPad(U32 joined, U32 previousConnected, U32 previousPressed,
                       U32 connected, U32 pressed, bool accepting) {
    if (joined && (connected & (1u << (joined - 1)))) return joined;
    const U32 edges = pressed & ~previousPressed & previousConnected & connected;
    return accepting && edges ? __builtin_ctz(edges) + 1 : 0;
}

static_assert(admitPad(0, 0, 0, 4, 4, true) == 0); // Held when detected.
static_assert(admitPad(0, 4, 0, 4, 4, true) == 3); // Released and pressed.
static_assert(admitPad(3, 5, 0, 5, 1, true) == 3); // Another pad cannot take over.
static_assert(admitPad(3, 5, 0, 1, 1, false) == 0); // Disconnection in the lobby.
}

extern "C" void prepare_specops_menu(void* context, Byte* menu) {
    if (reinterpret_cast<U32>(context) != contextAddress || !menu) return;
    auto& storage = *reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
    if (menu == storage.profile) ++storage.profileOpens;
    if (menu == storage.join) {
        ++storage.joinOpens;
        if (!storage.returningFromJoin) {
            storage.joinedPad = 0;
            storage.sampledMask = 0;
            storage.keyStateMask = 3u;
            refreshGuestDisplay(storage);
        }
        storage.returningFromJoin = true;
    }
    if (menu == storage.lobby) ++storage.lobbyOpens;
    if (!textEquals(field<const char*>(menu, 4), "main_specops")) return;
    ++storage.opens;
    const auto* items = field<const Byte* const*>(menu, menuItems);
    if (items == storage.items) {
        storage.profilePending = !storage.returningFromJoin;
        storage.returningFromJoin = false;
        return;
    }
    if (field<U32>(menu, menuItemCount) != originalCount || !items ||
            !items[24] || !items[28] || !items[48] ||
            !textEquals(field<const char*>(items[24], 0), soloButtonName) ||
            !textEquals(field<const char*>(items[28], 0), "SPECOPS_BUTTON_LIST_3") ||
            !textEquals(field<const char*>(items[48], 0), "SPECOPS_BUTTON_LIST_8")) {
        storage.status = 1;
        return;
    }

    storage.arenaEnd = storage.arena;
    for (U32 i = 0; i < originalCount; ++i) {
        const Byte* item = items[i];
        if (i == separator || (i >= insertAt && i < lastButtonEnd)) {
            auto* shifted = reserve<Byte>(storage, itemSize);
            if (!shifted) {
                storage.status = 2;
                return;
            }
            copyBytes(shifted, item, itemSize);
            const U32 row = i == separator ? 4 : (i - firstButton) / itemsPerRow;
            if (!moveDown(storage, shifted, row) ||
                    (field<U32>(shifted, itemType) == 1 && !updateFocus(storage, shifted, row))) {
                storage.status = 0x100 + i;
                return;
            }
            item = shifted;
        }
        storage.items[i < insertAt ? i : i + itemsPerRow] = item;
    }

    for (U32 i = 0; i < itemsPerRow; ++i) {
        auto* part = reserve<Byte>(storage, itemSize);
        if (!part) {
            storage.status = 3;
            return;
        }
        copyBytes(part, items[insertAt - itemsPerRow + i], itemSize);
        if (!moveDown(storage, part, splitRow - 1) ||
                (i == 0 && !updateFocus(storage, part, splitRow - 1, true)) ||
                ((i == 1 || i == 2) && !bindSplitIcon(storage, part))) {
            storage.status = 0x210 + i;
            return;
        }
        if (i == 0) {
            field<const char*>(part, 0) = newButtonName;
            field<const HandlerSet*>(part, itemAction) = appendScript(storage, actionScript);
        }
        if ((i == 0 && !field<const HandlerSet*>(part, itemAction)) ||
                (i == 3 && !setLabel(storage, part, newLabel))) {
            storage.status = 0x200 + i;
            return;
        }
        storage.items[insertAt + i] = part;
    }

    storage.status = 0x300;
    if (!preparePanels(storage, static_cast<Byte*>(context), menu)) return;
    field<const Byte* const*>(menu, menuItems) = storage.items;
    field<U32>(menu, menuItemCount) = originalCount + itemsPerRow;
    storage.activeMenu = menu;
    storage.profilePending = true;
    storage.status = 4;
}

extern "C" void poll_specops_join() {
    auto& storage = *reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
    if (storage.status != 4) return;
    const auto* context = reinterpret_cast<const Byte*>(contextAddress);
    const U32 count = field<U32>(context, menuStackCount);
    if (!count || count > 16) {
        storage.profilePending = false;
        return;
    }
    bool inSpecOps = false;
    bool showingProfile = false;
    bool joining = false;
    bool inRoom = false;
    for (U32 i = 0; i < count; ++i) {
        const auto* active = field<const Byte*>(context, menuStack + i * sizeof(Byte*));
        if (active == storage.activeMenu) inSpecOps = true;
        if (active == storage.profile) showingProfile = true;
        if (active == storage.join) joining = true;
        if (active == storage.lobby || active == storage.modes || active == storage.survival ||
                active == storage.missions || active == storage.survivalSetup || active == storage.missionSetup) {
            inRoom = true;
        }
    }
    if (storage.profilePending) {
        if (!inSpecOps || showingProfile) {
            storage.profilePending = false;
        } else {
            const auto* top = field<const Byte*>(context, menuStack + (count - 1) * sizeof(Byte*));
            if (top != storage.activeMenu && !textEquals(field<const char*>(top, 4), "main_selection")) return;
            // The native front end still owns the stack during main_specops onOpen.
            // Show the profile once its parent has finished opening.
            storage.profilePending = false;
            using NamedMenu = void (*)(const Byte*, const char*);
            reinterpret_cast<NamedMenu>(0x5262A0)(context, "main_selection");
            reinterpret_cast<NamedMenu>(0x544A50)(context, "mw3_so_profile");
            return;
        }
    }
    if (!joining && !inRoom) return;

    using GetTicks = U32 (__attribute__((stdcall)) *)();
    const U32 now = api<GetTicks>(0x7E224C)();
    if (now - storage.lastPoll < 16) return;
    storage.lastPoll = now;
    ++storage.padPolls;
    if (!storage.xinputChecked) {
        storage.getPadState = loadXInput();
        loadKeyboardApi(storage);
        storage.xinputChecked = 1;
    }
    U32 connected = 0;
    U32 pressed = 0;
    U32 backPressed = 0;
    for (U32 i = 0; storage.getPadState && i < 4; ++i) {
        PadState pad;
        if (storage.getPadState(i, &pad) != 0) continue;
        connected |= 1u << i;
        if (pad.buttons & 0x1010) pressed |= 1u << i; // A or START
        if (pad.buttons & 0x2000) backPressed |= 1u << i; // B
    }
    const bool focused = menuHasFocus(storage);
    const bool tabDown = focused && storage.getKeyState && (storage.getKeyState(0x09) < 0);
    const bool backKeyDown = focused && storage.getKeyState && (storage.getKeyState(0x08) < 0);
    const bool tabPressed = tabDown && !(storage.keyStateMask & 1u);
    const bool backKeyPressed = backKeyDown && !(storage.keyStateMask & 2u);

    const U32 oldPad = storage.joinedPad;
    const U32 newPresses = pressed & ~storage.pressedMask;
    if (oldPad == keyboardSeat) {
        storage.joinedPad = keyboardSeat;
        if (joining && !inRoom && backKeyPressed) {
            storage.joinedPad = 0;
        }
    } else {
        storage.joinedPad = admitPad(oldPad, storage.sampledMask, storage.pressedMask,
                                     connected, pressed, joining && !inRoom);
        if (joining && !inRoom && oldPad && ((backPressed & ~storage.backPressedMask) & (1u << (oldPad - 1)))) {
            storage.joinedPad = 0;
        }
        if (joining && !inRoom && storage.joinedPad == 0 && tabPressed) {
            storage.joinedPad = keyboardSeat;
        }
    }
    storage.keyStateMask = (tabDown ? 1u : 0u) | (backKeyDown ? 2u : 0u);
    storage.connectedMask = connected;
    storage.pressedMask = pressed;
    storage.backPressedMask = backPressed;
    storage.sampledMask = connected;

    refreshGuestDisplay(storage);
    const bool xinputContinue = oldPad >= 1 && oldPad <= 4 && storage.joinedPad == oldPad &&
                                (newPresses & (1u << (oldPad - 1)));
    const bool keyboardContinue = oldPad == keyboardSeat && storage.joinedPad == keyboardSeat && tabPressed;
    if (joining && !inRoom && (xinputContinue || keyboardContinue)) {
        using RunAction = void (*)(const Byte*, Byte*, const HandlerSet*);
        reinterpret_cast<RunAction>(0x61D050)(context, storage.joinContinue, storage.continueToLobby);
    }
}
