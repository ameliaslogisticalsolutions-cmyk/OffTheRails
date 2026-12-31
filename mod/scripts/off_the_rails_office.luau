--!strict
-- Leonida: Off The Rails: the driver's office. Its icon on the map, and changing into a uniform. The mod says over VISE's
-- events what to do; the menu itself is the mod's.
--
-- A uniform is what one of the game's own people wears. One of them is made behind the player for a moment, unseen, and their
-- clothes are copied, as in "Dressing a Ped From an Outfit Collection" of VISE's cookbook. Only the clothes: the player keeps
-- their own head, hair and skin.
--
-- The shift uniform is what the player wore when they saved it, one for Jason and one for Lucia. It is kept as a list of the
-- game's own items in this script's storage, so it is still there after a restart.

-- The names the game keeps the two under, player_jason and player_lucia. The people the player walks around as have other
-- models: see PEOPLE.
local JASON = "B7431D4F0C0A634F"
local LUCIA = "A6B910D64A400959"
local PEOPLE: { [string]: string } = {
    ["FBF1DAE41545B75D"] = JASON, -- player_story000_01
    ["6B13B6B43F959856"] = LUCIA, -- player_story000_00
    [JASON] = JASON,
    [LUCIA] = LUCIA,
}
-- Whose clothes they are, for each of the two. The game has no woman who drives a train, so Lucia gets a bus driver's.
local MODELS: { [string]: { [string]: string } } = {
    driver = {
        [JASON] = "0x0CCD4BBF3D72118F", -- vise-validate: model-hash (s_m_x_aa_drivertrain_00)
        [LUCIA] = "0xE9F3537086D0599A", -- vise-validate: model-hash (s_f_x_aa_driverbus_00)
    },
    -- Outdoor work clothes. There is no woman in construction among the game's people, so Lucia gets those of a
    -- sanitation worker.
    track = {
        [JASON] = "0x939E9A80FE0701D5", -- vise-validate: model-hash (s_m_x_aa_constructionworker_00)
        [LUCIA] = "0xAAE2B7D694A2EB9A", -- vise-validate: model-hash (s_f_x_aa_sanitationworker_00)
    },
    dock = {
        [JASON] = "0x5C112C5E731C43FB", -- vise-validate: model-hash (s_m_x_aa_dockworker_00)
        [LUCIA] = "0x3E23F87473452878", -- vise-validate: model-hash (s_f_x_aa_dockworker_00)
    },
    senior = {
        [JASON] = "0x4C7734F50820B5A9", -- vise-validate: model-hash (s_m_x_aa_airplanepilot_00)
        [LUCIA] = "0xFE5E4104BCFACA32", -- vise-validate: model-hash (s_f_x_aa_airlineattendant_00)
    },
}
-- The hi-vis vest, which no store sells: "0x<variant><item>", all in the variant "base". The first that the game takes is used.
-- Jason's first one is garment_s01_gilethivis_mr1_000_001, from the mission Too Much Baggage; Lucia's first one is that name for
-- her, which may not exist. The others are from VCIA Takedown and, for her, Day Release.
local VESTS: { [string]: { string } } = {
    [JASON] = { "0x44E21C90CCA1DBF9", "0x44E21C90B7C5501D" }, -- vise-validate: ignore
    [LUCIA] = { "0x44E21C90A20B26B9", "0x44E21C90C35391D3", "0x44E21C900DB6F9ED" }, -- vise-validate: ignore
}
local NAME = "off_the_rails_office"
local LABEL = "Driver's office"
local HEIGHT = 20 -- as for the stations: the map is flat
local BEHIND = 4.0 -- metres
local FIND_S = 12.0
local LOAD_S = 8.0
local SETTLE_S = 0.5 -- for their clothes to be there
local NOBODY = string.rep("\0", 16)

local function log(text: string)
    pcall(vise.log, "off_the_rails: office: " .. text)
end
local function tell(text: string)
    log(text)
    pcall(function()
        vise.subtitle.show(text, 6000)
    end)
end
local function native(name: string, sig: string, ...: any): any
    return vise.native.call(name, sig, ...)
end
local function plain(model: any): string
    if type(model) == "number" then
        return string.format("%016X", model)
    end
    local hex = string.upper((string.gsub(tostring(model), "^0[xX]", "")))
    return string.rep("0", 16 - #hex) .. hex
end

-- Which of the two someone is, by their model. If the list does not know it, the game is asked for the models of the two.
local function who_is(ped: string): (string?, string)
    local model = plain(native("ENTITY::GET_ENTITY_MODEL", "h->u64", ped))
    if PEOPLE[model] ~= nil then
        return PEOPLE[model], model
    end
    for who, name in { [JASON] = "player_jason", [LUCIA] = "player_lucia" } do
        local ok, theirs = pcall(vise.native.call, "PERSCHAR::_GET_PERSCHAR_MODEL_NAME", "u32->u64", vise.joaat(name))
        if ok and theirs ~= nil and plain(theirs) == model then
            return who, model
        end
    end
    return nil, model
end

-- ---- the icon

local spot: { x: number, y: number }? = nil
local drawn: { x: number, y: number }? = nil
local sprite: number? = nil
local style: number? = nil
local label: number? = nil
local blip: number? = nil
local icon_wait, icon_tries, icon_check = 0.0, 0, 0.0

local function made(f: any, ...: any): number?
    if type(f) ~= "function" then
        return nil
    end
    local ok, id = pcall(f, ...)
    return if ok and type(id) == "number" and id ~= 0 then id else nil
end
local function remove_icon()
    if blip ~= nil then
        local at = buffer.create(4)
        buffer.writei32(at, 0, blip)
        pcall(vise.native.call, "MAP::REMOVE_BLIP", "buf->", at)
        blip, drawn = nil, nil
    end
end
local function step_icon(dt: number)
    if blip ~= nil and drawn ~= spot then
        remove_icon()
    end
    icon_wait -= dt
    if spot == nil or icon_wait > 0 or icon_tries >= 5 then
        return
    end
    if blip ~= nil then
        -- the game drops icons when a save is loaded
        icon_wait = 3
        local ok, x, y, z = pcall(vise.native.call, "MAP::GET_BLIP_COORDS", "i32->v3", blip)
        if ok and x == 0 and y == 0 and z == 0 then
            blip, drawn = nil, nil
        end
        return
    end
    local ui: any = vise.gameui
    if type(ui) ~= "table" or type(ui.map) ~= "table" then
        icon_tries = 5
        return
    end
    sprite = sprite or made(ui.map.sprite_add, NAME, { image = "off_the_rails/office.png", frame = "none" })
    if sprite ~= nil then
        style = style or made(ui.map.style_add, NAME, { sprite = sprite, size = 1.0 })
    end
    if style ~= nil then
        blip = made(vise.native.call, "MAP::BLIP_ADD_FOR_COORDS", "u32,v3->i32", style, spot.x, spot.y, HEIGHT)
    end
    if blip == nil then
        icon_wait, icon_tries = 20, icon_tries + 1
        log("no icon on the map yet")
        return
    end
    drawn = spot
    label = label or made(ui.text_key, LABEL)
    if label ~= nil then
        pcall(vise.native.call, "MAP::_BLIP_SET_TEXT_BY_HASH", "i32,u32->", blip, label)
    end
end

-- ---- the clothes

-- What of a look is the person and not their clothes. The names are the game's, as listed in VISE's cookbook.
local BODY = { "head", "heads", "hair", "hairstyles", "eyes", "skin", "teeth", "stubble" }
-- What of a look is clothes: the game's kinds of clothes, each also as "alt" and "proxy", and a few more names. What carries
-- neither these names nor those of BODY counts as the person too. The build of a body is such a piece, and people in the
-- street are thin or heavy by chance, so a uniform taken with it does not fit.
local KINDS = {
    "armorarm", "armorleg", "armortorso", "backpacks", "bandanas", "basebottoms", "basetops", "boots", "bracelets", "bras",
    "coats", "costume", "dress", "dufflebags", "fullbody", "gilets", "gloves", "goggles", "handbags", "hats", "headphones",
    "helmets", "hoodies", "jackets", "masks", "necklaces", "neckwear", "pants", "rings", "shades", "shirts", "shoes", "shorts",
    "skirts", "slings", "socks", "sweatshirts", "swimsuit", "tanktops", "tshirts", "vests", "watches",
}
local MORE_KINDS = {
    "tops", "bottoms", "bikini", "footwear", "accessories", "belts", "badges", "holsters", "ties", "scarves", "lanyards",
    "aprons", "undies", "tights", "headwear", "eyewear",
}
local NOTHING = "0x0000000000000000" -- past the last item
local PIECES_S = 5.0 -- for the game to know every piece of the shift uniform

type Look = { all: { string }, clothes: { string }, body: { string }, unnamed: { string } }

-- What each of the two wore before the first uniform.
local own: { [string]: number } = {}

type Work = {
    step: string, -- "make", "settle", "pieces", "load"
    who: string, -- JASON or LUCIA
    model: string,
    waited: number,
    x: number,
    y: number,
    z: number,
    maker: string?, -- whose clothes are copied
    ours: boolean, -- we made them, so they go again
    clothes: number?,
    keep: boolean, -- the collection is the copy of the player's own
    pieces: { string }?, -- of the shift uniform, still to be put together
    mine: { string }?, -- the body they go on, if they are only clothes
    look: string?,
}
local work: Work? = nil

local function player(): string
    return native("PLAYER::PLAYER_PED_ID", "->h")
end
local function release(clothes: number?)
    if clothes ~= nil then
        pcall(vise.native.call, "MISC::_RELEASE_OUTFIT_COLLECTION", "i32->", clothes)
    end
end
-- A copy of what someone wears, or nothing.
local function copy(ped: string): number?
    local clothes = native("MISC::_REQUEST_OUTFIT_COLLECTION", "->i32")
    local ok, copied = pcall(vise.native.call, "MISC::_COPY_PED_OUTFIT_TO_COLLECTION", "h,i32->b", ped, clothes)
    if ok and copied == true then
        return clothes
    end
    release(clothes)
    return nil
end
local function items_of(clothes: number): { string }
    local items = {}
    for i = 0, 255 do
        local item = native("VISE::_GET_OUTFIT_COLLECTION_ITEM", "i32,i32->u64", clothes, i)
        if type(item) ~= "string" or item == NOTHING then
            break
        end
        table.insert(items, item)
    end
    return items
end
local function take_out(clothes: number, name: string)
    local tag = vise.joaat(name)
    for _ = 1, 64 do -- one item goes with each call
        if native("MISC::_REMOVE_OUTFIT_COLLECTION_ITEMS_WITH_TAG", "i32,u32->b", clothes, tag) ~= true then
            break
        end
    end
end
-- The items that are in the first list and not in the second.
local function without(items: { string }, others: { string }): { string }
    local other: { [string]: boolean } = {}
    for _, item in others do
        other[item] = true
    end
    local rest = {}
    for _, item in items do
        if not other[item] then
            table.insert(rest, item)
        end
    end
    return rest
end
-- What is in a collection, as the game's items, and which of them are clothes. Nothing if this VISE cannot tell. The collection
-- is used up.
local function sorted(clothes: number): Look?
    local look: Look = { all = {}, clothes = {}, body = {}, unnamed = {} }
    local ok, err = pcall(function()
        look.all = items_of(clothes)
        for _, name in BODY do
            take_out(clothes, name)
        end
        local rest = items_of(clothes)
        for _, name in KINDS do
            take_out(clothes, name)
            take_out(clothes, "alt" .. name)
            take_out(clothes, "proxy" .. name)
        end
        for _, name in MORE_KINDS do
            take_out(clothes, name)
        end
        look.unnamed = items_of(clothes)
        look.clothes = without(rest, look.unnamed)
        look.body = without(look.all, look.clothes)
    end)
    release(clothes)
    if not ok then
        log("the items cannot be read: " .. tostring(err))
        return nil
    end
    return look
end
local function look_of(ped: string): Look?
    local clothes = copy(ped)
    return if clothes ~= nil then sorted(clothes) else nil
end
-- One collection of all these items, or how many of them the game does not know right now.
local function gather(body: { string }, clothes: { string }): (number?, number)
    local together = native("MISC::_REQUEST_OUTFIT_COLLECTION", "->i32")
    local missing = 0
    local ok, err = pcall(function()
        for _, items in { body, clothes } do
            for _, item in items do
                if native("MISC::_INSERT_OUTFIT_COLLECTION_ITEM", "i32,u64->b", together, item) ~= true then
                    missing += 1
                end
            end
        end
    end)
    if ok and missing == 0 then
        return together, 0
    end
    release(together)
    if not ok then
        error(err, 0)
    end
    return nil, missing
end
-- The clothes of people in the street are only loaded while such a person is near, or while they are asked for. So the last
-- ones the player put on here stay asked for, and are asked for again with a shift uniform that has some of them.
type Source = { model: string, outfit: number }
local sources: { [string]: Source } = {}
local asked: { [string]: string } = {}
local function ask_for(who: string, source: Source?)
    local before = asked[who]
    asked[who], sources[who] = nil :: any, nil :: any
    if source ~= nil then
        local ok, request = pcall(vise.native.call, "VISE::_REQUEST_MODEL_OUTFIT", "u64,u32->h", source.model, source.outfit)
        if ok and type(request) == "string" and request ~= NOBODY then
            asked[who], sources[who] = request, source
        else
            log("the clothes of that person cannot be kept loaded")
        end
    end
    if before ~= nil then
        pcall(vise.native.call, "MISC::_RELEASE_OUTFIT_REQUEST", "h->", before)
    end
end

-- A person's clothes on the player's own body. If the two cannot be told apart, everything the person wears, as it is.
local function borrowed(maker: string): number?
    local mine, theirs = look_of(player()), look_of(maker)
    if mine ~= nil and theirs ~= nil and #mine.body > 0 and #theirs.body > 0 and #theirs.clothes > 0 then
        log(string.format("a uniform of %d pieces; left with its owner: %s", #theirs.clothes, table.concat(theirs.unnamed, " ")))
        local together, missing = gather(mine.body, theirs.clothes)
        if together ~= nil then
            return together
        end
        log(string.format("%d pieces of the uniform were refused", missing))
    end
    return copy(maker)
end

-- ---- the shift uniform

local function strings(value: any): { string }
    local items = {}
    if type(value) == "table" then
        for _, item in value do
            if type(item) == "string" and string.match(item, "^0x%x+$") then
                table.insert(items, item)
            end
        end
    end
    return items
end
type Shift = { all: { string }, clothes: { string }, from: Source? }
local function saved(who: string): Shift?
    local ok, kept = pcall(vise.storage.get, "shift_" .. who)
    if not ok or type(kept) ~= "table" then
        return nil
    end
    local all, clothes = strings(kept.all), strings(kept.clothes)
    local from: Source? = nil
    if type(kept.model) == "string" and string.match(kept.model, "^0x%x+$") and type(kept.outfit) == "number" then
        from = { model = kept.model, outfit = kept.outfit }
    end
    return if #all > 0 and #clothes > 0 then { all = all, clothes = clothes, from = from } else nil
end
-- A copy of it as long as the game runs, so that the game keeps the clothes loaded.
local held: { [string]: number } = {}

local function save_shift(who: string)
    local me = player()
    local look = look_of(me)
    if look == nil or #look.clothes == 0 then
        tell("Your clothes could not be read, so nothing was saved")
        return
    end
    local from = sources[who]
    local entry: any = { all = look.all, clothes = look.clothes }
    if from ~= nil then
        entry.model, entry.outfit = from.model, from.outfit
    end
    local ok, err = pcall(vise.storage.set, "shift_" .. who, entry)
    if not ok then
        log(tostring(err))
        tell("Your shift uniform could not be saved")
        return
    end
    release(held[who])
    held[who] = copy(me) :: any
    log(string.format("shift uniform saved for %s: %d items, %d of them clothes", who, #look.all, #look.clothes))
    tell(if who == JASON then "Saved as Jason's shift uniform" else "Saved as Lucia's shift uniform")
end

-- The closest person of that model at a place, never the player.
local function someone(model: string, x: number, y: number, z: number): string?
    local out = buffer.create(16)
    local found = native("PED::GET_CLOSEST_PED", "v3,f32,b,b,buf,b,b,b,b->b", x, y, z, 3.0, true, true, out, false, false, false, false)
    if found ~= true then
        return nil
    end
    local ped = buffer.readstring(out, 0, 16)
    if ped == NOBODY or ped == player() or plain(native("ENTITY::GET_ENTITY_MODEL", "h->u64", ped)) ~= plain(model) then
        return nil
    end
    return ped
end
local function send_away(w: Work)
    local ped = w.maker
    w.maker = nil
    if ped == nil or not w.ours then
        return
    end
    pcall(vise.native.call, "ENTITY::SET_ENTITY_AS_MISSION_ENTITY", "h,b,b->", ped, true, true)
    local handle = buffer.create(16)
    buffer.writestring(handle, 0, ped, 16)
    pcall(vise.native.call, "PED::DELETE_PED", "buf->", handle)
end
local function stop(w: Work)
    send_away(w)
    if not w.keep then
        release(w.clothes)
    end
    work = nil
end

local function begin(wear: string)
    if work ~= nil then
        tell("Still changing clothes")
        return
    end
    local me = player()
    local who, model = who_is(me)
    if who == nil then
        log("the player's model is " .. model .. ", which is neither Jason's nor Lucia's")
        tell("Your character does not have Jason's or Lucia's own model, maybe because of another mod, so the uniforms do not fit")
        return
    end
    local x, y, z = native("ENTITY::GET_ENTITY_COORDS", "h->v3", me)
    local w: Work = { step = "load", who = who, model = "", waited = 0, x = x, y = y, z = z, ours = false, keep = false }
    if wear == "save" then
        save_shift(who)
        return
    end
    if wear == "own" then
        w.clothes, w.keep = own[who], true
        if w.clothes == nil then
            tell("You have not changed here since the game started. Use a wardrobe for your own clothes")
            return
        end
        if not native("VISE::_LOAD_OUTFIT_COLLECTION", "i32->b", w.clothes) then
            own[who] = nil
            tell("Your own clothes could not be loaded. Use a wardrobe")
            return
        end
        work = w
        return
    end
    if wear == "vest" then
        local clothes = copy(me)
        if clothes == nil then
            tell("Your clothes could not be read, so there is no vest")
            return
        end
        w.clothes = clothes
        local taken: string? = nil
        local ok, err = pcall(function()
            for _, item in VESTS[who] do
                local takes = native("MISC::_INSERT_OUTFIT_COLLECTION_ITEM", "i32,u64->b", clothes, item) == true
                log(string.format("hi-vis vest %s: %s", item, if takes then "taken" else "refused"))
                if takes then
                    taken = item
                    break
                end
            end
        end)
        if not ok then
            log(tostring(err))
        end
        if taken == nil or not native("VISE::_LOAD_OUTFIT_COLLECTION", "i32->b", clothes) then
            release(clothes)
            tell("The game does not have the hi-vis vest ready here")
            return
        end
        work = w
        return
    end
    local shift = if wear == "shift" then saved(who) else nil
    local models = MODELS[if wear == "shift" then "driver" else wear] -- the usual one until there is a saved one
    if models == nil then
        return
    end
    -- First a copy of what the player wears. Without a way back there is no uniform.
    if own[who] == nil then
        own[who] = copy(me) :: any
        if own[who] == nil then
            tell("Your own clothes could not be kept, so you stay in them")
            return
        end
    end
    if shift ~= nil then
        local mine = look_of(me)
        w.pieces, w.step = {}, "pieces"
        -- The hair and beard of today, not of the day it was saved.
        if mine ~= nil and #mine.body > 0 and #shift.all > #shift.clothes then
            w.pieces, w.mine = shift.clothes, mine.body
        else
            w.pieces = shift.all
        end
        if shift.from ~= nil then
            ask_for(who, shift.from)
        end
        work = w
        return
    end
    w.model, w.step = models[who], "make"
    local turned = native("ENTITY::GET_ENTITY_HEADING", "h->f32", me)
    w.x, w.y = x + math.sin(turned) * BEHIND, y - math.cos(turned) * BEHIND -- it is in radians
    -- Someone like that who stands there already is only copied, not taken away.
    w.maker = someone(w.model, w.x, w.y, w.z)
    if w.maker ~= nil then
        w.step = "settle"
    else
        if native("VISE::_CREATE_PED", "u64,v3,f32->i32", w.model, w.x, w.y, w.z, turned) ~= 1 then
            tell("The game has no uniform for you right now. Try again in a moment")
            return
        end
        w.ours = true
    end
    work = w
end

local function step_work(w: Work, dt: number)
    w.waited += dt
    if w.step == "make" then
        local ped = someone(w.model, w.x, w.y, w.z)
        if ped ~= nil then
            w.maker, w.step, w.waited = ped, "settle", 0
            pcall(vise.native.call, "ENTITY::SET_ENTITY_VISIBLE", "h,b->", ped, false)
        elseif w.waited > FIND_S then
            stop(w)
            tell("The uniform did not come. Try again in a moment")
        end
    elseif w.step == "settle" then
        if w.waited < SETTLE_S then
            return
        end
        local maker = w.maker
        if maker == nil or not native("ENTITY::DOES_ENTITY_EXIST", "h->b", maker) then
            stop(w)
            tell("The uniform did not come. Try again in a moment")
            return
        end
        local outfit = native("PED::_GET_EQUIPPED_OUTFIT_FOR_PED", "h->u32", maker)
        ask_for(w.who, if type(outfit) == "number" and outfit ~= 0 then { model = w.model, outfit = outfit } else nil)
        w.clothes = borrowed(maker)
        if w.clothes == nil or not native("VISE::_LOAD_OUTFIT_COLLECTION", "i32->b", w.clothes) then
            stop(w)
            tell("The uniform could not be copied")
            return
        end
        w.step, w.waited = "load", 0
    elseif w.step == "pieces" then
        local together, missing = gather({}, w.pieces or {})
        if together ~= nil and w.mine ~= nil then
            -- One saved before 0.6.23 can have the build of someone else's body among its clothes.
            local look = sorted(together)
            local clothes = if look ~= nil and #look.clothes > 0 then look.clothes else w.pieces or {}
            together, missing = gather(w.mine, clothes)
        end
        if together ~= nil then
            w.clothes = together
            if not native("VISE::_LOAD_OUTFIT_COLLECTION", "i32->b", together) then
                stop(w)
                tell("Your shift uniform could not be put on")
                return
            end
            w.step, w.waited = "load", 0
        elseif w.waited > PIECES_S then
            stop(w)
            log(string.format("%d pieces of the shift uniform are not known to the game", missing))
            tell("The game does not have your shift uniform ready. Put it on at a wardrobe and save it here again")
        end
    else
        -- Whoever the copy is from stays until the clothes are on, so that the game keeps them loaded.
        local look = w.look or native("MISC::_GET_APPEARANCE_OF_OUTFIT_COLLECTION", "i32->h", w.clothes)
        w.look = look
        if native("MISC::_HAS_OUTFIT_REQUEST_LOADED", "h->b", look) then
            local me = player()
            if who_is(me) == w.who then -- not after a switch to the other one
                native("INVENTORY::_APPLY_INVENTORY_ITEM_TO_PED", "h,h,b->b", me, look, false)
                log("changed clothes")
                if w.keep then -- the next uniform starts from what the player wears then
                    own[w.who], w.keep = nil, false
                    ask_for(w.who, nil)
                end
            end
            stop(w)
        elseif w.waited > LOAD_S then
            stop(w)
            tell("The clothes did not load in time")
        end
    end
end

-- ---- what the mod says

local wanted: string? = nil

-- VISE hands the text over as it is, or already read.
local function read(payload: any): any
    if type(payload) == "table" and payload.payload ~= nil then
        payload = payload.payload
    end
    if type(payload) == "string" then
        return {
            wear = string.match(payload, '"wear":"(%a+)"'),
            show = string.find(payload, '"show":true', 1, true) ~= nil,
            x = tonumber(string.match(payload, '"x":(%-?[%d%.]+)')),
            y = tonumber(string.match(payload, '"y":(%-?[%d%.]+)')),
        }
    end
    return if type(payload) == "table" then payload else {}
end
pcall(vise.events.on, "off_the_rails:uniform", function(payload: any)
    local wear = read(payload).wear
    if type(wear) == "string" then
        wanted = wear
    end
end)
pcall(vise.events.on, "off_the_rails:office", function(payload: any)
    local p = read(payload)
    if p.show ~= true or type(p.x) ~= "number" or type(p.y) ~= "number" then
        spot = nil
    elseif spot == nil or spot.x ~= p.x or spot.y ~= p.y then
        spot = { x = p.x, y = p.y }
        icon_wait, icon_tries = 0, 0
    end
end)

vise.on_tick(function(dt: number)
    if not vise.native.available() then
        return
    end
    local ok, err = pcall(step_icon, dt)
    if not ok then
        icon_tries, icon_wait = 5, 1e9
        log("the icon stopped: " .. tostring(err))
    end
    ok, err = pcall(function()
        local wear = wanted
        wanted = nil
        if wear ~= nil then
            begin(wear)
        elseif work ~= nil then
            step_work(work, dt)
        end
    end)
    if not ok then
        tell("Changing clothes does not work here")
        log(tostring(err))
        if work ~= nil then
            pcall(stop, work)
        end
        work = nil
    end
end)

vise.on_unload(function(reason: string)
    if reason == "shutdown" then
        return
    end
    if work ~= nil then
        pcall(stop, work)
    end
    for _, clothes in own do
        release(clothes)
    end
    for _, clothes in held do
        release(clothes)
    end
    ask_for(JASON, nil)
    ask_for(LUCIA, nil)
    remove_icon()
    local ui: any = vise.gameui
    if style ~= nil then
        pcall(ui.map.style_remove, style)
    end
    if sprite ~= nil then
        pcall(ui.map.sprite_remove, sprite)
    end
    if label ~= nil then
        pcall(ui.text_key_release, label)
    end
end)
