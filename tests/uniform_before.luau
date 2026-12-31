-- The office's script against stand-ins for VISE and the game's clothes. Put together and run with Luau:
--   cat uniform_before.luau ../mod/scripts/off_the_rails_office.luau uniform_after.luau > /tmp/uniform.luau && luau /tmp/uniform.luau
-- Clothes are strings "0x<variant><item>"; an item whose number starts with B is part of the body.
local storage: { [string]: any } = {}
local handlers: { [string]: (any) -> () } = {}
local tick: any, unload: any
local said: { string } = {}
local JASON_M, LUCIA_M = "0xFBF1DAE41545B75D", "0x6B13B6B43F959856" -- player_story000_01 and _00, as in the game
local ME, THEM, NONE16 = string.rep("m", 16), string.rep("t", 16), string.rep("\0", 16)
local LOOK, REQ = string.rep("l", 16), string.rep("r", 16)
local me_model, their_model = JASON_M, ""
local other_lucia = LUCIA_M
local there = false
local wears: { [string]: { string } } = {
    [ME] = { "0x44E21C90B0000001", "0x44E21C90D0000001", "0x44E21C90A0000001" },
    [THEM] = { "0x44E21C90B0000009", "0x44E21C90D0000009", "0x44E21C90C0000009" },
}
local loaded: { [string]: boolean } = {} -- items the game knows
local sets: { [number]: { string } } = {}
local next_set, live, requests, last_loaded = 0, 0, 0, 0
local function named(item: string): string?
    local first = string.sub(item, 11, 11)
    return if first == "B" then "head" elseif first == "D" then nil else "jackets"
end
local game: { [string]: (...any) -> any } = {
    ["PLAYER::PLAYER_PED_ID"] = function() return ME end,
    ["ENTITY::GET_ENTITY_MODEL"] = function(p) return if p == ME then me_model else their_model end,
    ["PERSCHAR::_GET_PERSCHAR_MODEL_NAME"] = function(name) return if name == "player_lucia" then other_lucia else JASON_M end,
    ["ENTITY::GET_ENTITY_COORDS"] = function() return 1, 2, 3 end,
    ["ENTITY::GET_ENTITY_HEADING"] = function() return 0 end,
    ["ENTITY::DOES_ENTITY_EXIST"] = function() return there end,
    ["ENTITY::SET_ENTITY_VISIBLE"] = function() end,
    ["ENTITY::SET_ENTITY_AS_MISSION_ENTITY"] = function() end,
    ["PED::DELETE_PED"] = function() there = false end,
    ["PED::GET_CLOSEST_PED"] = function(_, _, _, _, _, _, out) if there then buffer.writestring(out, 0, THEM, 16) end return there end,
    ["PED::_GET_EQUIPPED_OUTFIT_FOR_PED"] = function() return 7 end,
    ["VISE::_CREATE_PED"] = function(model) their_model, there = model, true return 1 end,
    ["VISE::_REQUEST_MODEL_OUTFIT"] = function() requests += 1 loaded["0x44E21C90C0000009"] = true return REQ end,
    ["MISC::_RELEASE_OUTFIT_REQUEST"] = function() requests -= 1 end,
    ["MISC::_REQUEST_OUTFIT_COLLECTION"] = function() next_set += 1 live += 1 sets[next_set] = {} return next_set end,
    ["MISC::_RELEASE_OUTFIT_COLLECTION"] = function(c) if sets[c] then live -= 1 sets[c] = nil end end,
    ["MISC::_COPY_PED_OUTFIT_TO_COLLECTION"] = function(p, c) sets[c] = table.clone(wears[p]) return true end,
    ["VISE::_GET_OUTFIT_COLLECTION_ITEM"] = function(c, i) return sets[c][i + 1] or "0x0000000000000000" end,
    ["MISC::_INSERT_OUTFIT_COLLECTION_ITEM"] = function(c, item) if not loaded[item] then return false end table.insert(sets[c], item) return true end,
    ["MISC::_REMOVE_OUTFIT_COLLECTION_ITEMS_WITH_TAG"] = function(c, tag)
        for i, item in sets[c] do if tag == named(item) then table.remove(sets[c], i) return true end end
        return false
    end,
    ["VISE::_LOAD_OUTFIT_COLLECTION"] = function(c) last_loaded = c return sets[c] ~= nil and #sets[c] > 0 end,
    ["MISC::_GET_APPEARANCE_OF_OUTFIT_COLLECTION"] = function() return LOOK end,
    ["MISC::_HAS_OUTFIT_REQUEST_LOADED"] = function() return true end,
    ["INVENTORY::_APPLY_INVENTORY_ITEM_TO_PED"] = function() wears[ME] = table.clone(sets[last_loaded]) return true end,
}
local vise: any = {
    log = function(text) print("    " .. text) end,
    subtitle = { show = function(text) table.insert(said, text) end },
    joaat = function(text) return text end,
    gameui = nil,
    storage = { get = function(k) return storage[k] end, set = function(k, v) storage[k] = v end },
    events = { on = function(name, f) handlers[name] = f end },
    on_tick = function(f) tick = f end,
    on_unload = function(f) unload = f end,
    native = { available = function() return true end, call = function(name, _, ...)
        local f = game[name]
        if f == nil then error("not stood in for: " .. name) end
        return f(...)
    end },
}
for _, item in { "0x44E21C90B0000001", "0x44E21C90D0000001", "0x44E21C90D0000009", "0x44E21C90A0000001", "0x44E21C90CCA1DBF9" } do loaded[item] = true end
