--!strict
-- Leonida: Off The Rails: a train icon on the map and the radar at every station. The mod hands this script to
-- VISE, whose map styles draw the icon.

type Station = { name: string, x: number, y: number }

local STATIONS: { Station } = {
    { name = "Ambrosia", x = -2289, y = 3733 },
    { name = "Capri", x = -6540, y = 534 },
    { name = "Courthouse", x = -637, y = 358 },
    { name = "Crosstown", x = -654, y = 995 },
    { name = "Downtown", x = -864, y = -406 },
    { name = "Downtown North", x = -530, y = -4 },
    { name = "Draper Island", x = -7300, y = 4853 },
    { name = "Grayson", x = -5490, y = 6759 },
    { name = "Manatees Stadium", x = -1540, y = 1181 },
    { name = "Millport", x = -754, y = 6198 },
    { name = "Peacock Bay", x = -1276, y = -1500 },
    { name = "Port Gellhorn", x = -6602, y = 3591 },
    { name = "Shoreline Park", x = -413, y = -245 },
    { name = "SND Data Center", x = -4372, y = -1902 },
    { name = "Tequesta", x = -913, y = -1225 },
    { name = "Tequesta North", x = -832, y = -815 },
    { name = "Vice City Airport Central", x = -1579, y = -279 },
    { name = "Vice City Airport Central", x = -1589, y = -171 },
    { name = "Vice City Airport Terminal", x = -2152, y = -780 },
    { name = "Vice City Airport Village", x = -2214, y = 135 },
    { name = "Vice City Arts Center", x = -570, y = 739 },
    { name = "Vice City Central", x = -1544, y = -193 },
    { name = "Vice Civic Center", x = -830, y = 53 },
    { name = "Vice Civic Center", x = -838, y = 93 },
    { name = "Waning Sands", x = 1, y = 3952 },
}

local NAME = "off_the_rails_station"
local HEIGHT = 20 -- the map is flat; the radar only shows an arrow for things far above or below
local PER_TICK = 5
local CHECK_EVERY = 3.0
local RETRY_EVERY = 20.0
local TRIES = 5

local shown = true
local sprite: number? = nil
local style: number? = nil
local labels: { [string]: number } = {}
local blips: { [number]: number } = {}
local wait = 0.0
local check_in = 0.0
local tries = 0
local told = false
local goal: Station? = nil -- where the freight job wants the player
local goal_blip: number? = nil
local way_id = 0 -- the way the train goes, as dots along the track
local way: { { x: number, y: number } } = {}
local way_from = 0 -- how many of them the train has passed
local dots: { [number]: number } = {}
local dot_sprite: number? = nil
local dot_style: number? = nil
local dot_failed = false

local function log(text: string)
    pcall(vise.log, "off_the_rails: " .. text)
end

-- The answer of a VISE call that gives a number, or nil and why not.
local function made(f: any, ...: any): (number?, string?)
    if type(f) ~= "function" then
        return nil, "this VISE does not have it"
    end
    local ok, id, err = pcall(f, ...)
    if ok and type(id) == "number" and id ~= 0 then
        return id, nil
    end
    return nil, tostring(if ok then err else id)
end

local function remove_blip(id: number)
    -- The game reads the id through a pointer.
    local at = buffer.create(4)
    buffer.writei32(at, 0, id)
    pcall(vise.native.call, "MAP::REMOVE_BLIP", "buf->", at)
end

local function remove_goal()
    if goal_blip ~= nil then
        remove_blip(goal_blip)
        goal_blip = nil
    end
end

local function remove_blips()
    for i, id in blips do
        remove_blip(id)
        blips[i] = nil
    end
end

local function remove_dots()
    for i, id in dots do
        remove_blip(id)
        dots[i] = nil
    end
end

local function clear()
    remove_blips()
    remove_dots()
    remove_goal()
    local ui: any = vise.gameui
    if style ~= nil then
        pcall(ui.map.style_remove, style)
        style = nil
    end
    if dot_style ~= nil then
        pcall(ui.map.style_remove, dot_style)
        dot_style = nil
    end
    if dot_sprite ~= nil then
        pcall(ui.map.sprite_remove, dot_sprite)
        dot_sprite = nil
    end
    if sprite ~= nil then
        pcall(ui.map.sprite_remove, sprite)
        sprite = nil
    end
    for name, key in labels do
        pcall(ui.text_key_release, key)
        labels[name] = nil
    end
end

local function ready(): boolean
    if style ~= nil then
        return true
    end
    local ui: any = vise.gameui
    if type(ui) ~= "table" or type(ui.map) ~= "table" then
        log("this VISE cannot draw map icons")
        return false
    end
    local why: string?
    if sprite == nil then
        sprite, why = made(ui.map.sprite_add, NAME, { image = "off_the_rails/station.png", frame = "none" })
        if sprite == nil then
            log("could not load the station icon: " .. tostring(why))
            return false
        end
    end
    style, why = made(ui.map.style_add, NAME, { sprite = sprite, size = 1.0 })
    if style == nil then
        log("could not make the station icon: " .. tostring(why))
        return false
    end
    return true
end

local function add(station: Station, name: string): number?
    local id, why = made(vise.native.call, "MAP::BLIP_ADD_FOR_COORDS", "u32,v3->i32", style, station.x, station.y, HEIGHT)
    if id == nil then
        log("the game made no icon for " .. station.name .. ": " .. tostring(why))
        return nil
    end
    local key: number? = labels[name]
    if key == nil then
        key = made((vise.gameui :: any).text_key, name)
        if key ~= nil then
            labels[name] = key
        end
    end
    if key ~= nil then
        pcall(vise.native.call, "MAP::_BLIP_SET_TEXT_BY_HASH", "i32,u32->", id, key)
    end
    return id
end

local function dots_ready(): boolean
    if dot_style ~= nil then
        return true
    end
    local ui: any = vise.gameui
    if dot_failed or type(ui) ~= "table" or type(ui.map) ~= "table" then
        return false
    end
    local why: string?
    dot_sprite, why = made(ui.map.sprite_add, NAME .. "_way", { image = "off_the_rails/way.png", frame = "none" })
    if dot_sprite ~= nil then
        dot_style, why = made(ui.map.style_add, NAME .. "_way", { sprite = dot_sprite, size = 0.5 })
    end
    if dot_style == nil then
        dot_failed = true
        log("the way cannot be shown on the map: " .. tostring(why))
        return false
    end
    return true
end

-- Dots that the train has passed go, and those that are missing come, a few at a time.
local function step_way()
    for i, id in dots do
        if i <= way_from or way[i] == nil then
            remove_blip(id)
            dots[i] = nil
        end
    end
    if #way == 0 or not dots_ready() then
        return
    end
    local count = 0
    for i = way_from + 1, #way do
        if dots[i] == nil then
            if count >= PER_TICK then
                return
            end
            count += 1
            local id, why = made(vise.native.call, "MAP::BLIP_ADD_FOR_COORDS", "u32,v3->i32", dot_style, way[i].x, way[i].y, HEIGHT)
            if id == nil then
                dot_failed = true
                way = {}
                log("the game made no dot for the way: " .. tostring(why))
                return
            end
            dots[i] = id
        end
    end
end

-- The game drops icons when a save is loaded. One it does not know is at 0, 0, 0.
local function forget_lost()
    for i, id in blips do
        local ok, x, y, z = pcall(vise.native.call, "MAP::GET_BLIP_COORDS", "i32->v3", id)
        if ok and x == 0 and y == 0 and z == 0 then
            blips[i] = nil
        end
    end
    for i, id in dots do
        local ok, x, y, z = pcall(vise.native.call, "MAP::GET_BLIP_COORDS", "i32->v3", id)
        if ok and x == 0 and y == 0 and z == 0 then
            dots[i] = nil
        end
    end
    if goal_blip ~= nil then
        local ok, x, y, z = pcall(vise.native.call, "MAP::GET_BLIP_COORDS", "i32->v3", goal_blip)
        if ok and x == 0 and y == 0 and z == 0 then
            goal_blip = nil
        end
    end
end

local function step(dt: number)
    if not shown and goal == nil and #way == 0 then
        if next(blips) ~= nil or next(dots) ~= nil or style ~= nil or dot_style ~= nil then
            clear()
        end
        return
    end
    if not shown and next(blips) ~= nil then
        remove_blips()
    end
    wait -= dt
    if wait > 0 or tries >= TRIES or not vise.native.available() then
        return
    end
    if not ready() then
        wait = RETRY_EVERY
        tries += 1
        return
    end
    check_in -= dt
    if check_in <= 0 then
        check_in = CHECK_EVERY
        forget_lost()
    end
    if goal ~= nil and goal_blip == nil then
        goal_blip = add(goal, goal.name)
        if goal_blip == nil then
            wait = RETRY_EVERY
            tries += 1
            return
        end
    end
    step_way()
    if not shown then
        return
    end
    local count = 0
    for i, station in STATIONS do
        if blips[i] == nil then
            if count >= PER_TICK then
                return
            end
            count += 1
            local id = add(station, station.name .. " Station")
            if id == nil then
                wait = RETRY_EVERY
                tries += 1
                return
            end
            blips[i] = id
        end
    end
    if not told then
        told = true
        log(string.format("%d stations on the map", #STATIONS))
    end
end

-- The setting in the pause menu. VISE hands the text over as it is, or already read.
local function on_setting(payload: any)
    if type(payload) == "table" and payload.payload ~= nil then
        payload = payload.payload
    end
    local on: boolean
    if type(payload) == "string" then
        on = string.find(payload, "false", 1, true) == nil
    elseif type(payload) == "table" then
        on = payload.show ~= false
    else
        return
    end
    if on ~= shown then
        shown = on
        tries, wait = 0, 0
    end
end
pcall(vise.events.on, "off_the_rails:stations", on_setting)

-- The place the freight job is about, or none.
local function on_freight(payload: any)
    if type(payload) == "table" and payload.payload ~= nil then
        payload = payload.payload
    end
    if type(payload) == "string" then
        local x, y = string.match(payload, '"x":(%-?[%d%.]+),"y":(%-?[%d%.]+)')
        payload = {
            show = string.find(payload, '"show":true', 1, true) ~= nil,
            x = tonumber(x),
            y = tonumber(y),
            name = string.match(payload, '"name":"([^"]*)"'),
        }
    end
    if type(payload) ~= "table" then
        return
    end
    remove_goal()
    goal = nil
    if payload.show == true and type(payload.x) == "number" and type(payload.y) == "number" then
        goal = { name = tostring(payload.name or "Freight"), x = payload.x, y = payload.y }
        tries, wait = 0, 0
    end
end
pcall(vise.events.on, "off_the_rails:freight", on_freight)

-- The way of the train that the player drives, or none.
local function on_way(payload: any)
    if type(payload) == "table" and payload.payload ~= nil then
        payload = payload.payload
    end
    if type(payload) == "string" then
        payload = {
            id = tonumber(string.match(payload, '"id":(%d+)')),
            from = tonumber(string.match(payload, '"from":(%d+)')),
            points = string.match(payload, '"points":"([^"]*)"'),
        }
    end
    if type(payload) ~= "table" or type(payload.id) ~= "number" then
        return
    end
    if payload.id == 0 then
        way_id, way, way_from = 0, {}, 0
        return
    end
    if type(payload.points) == "string" and payload.id ~= way_id then
        remove_dots()
        way_id, way = payload.id, {}
        for x, y in string.gmatch(payload.points, "(%-?%d+),(%-?%d+);") do
            table.insert(way, { x = tonumber(x) :: number, y = tonumber(y) :: number })
        end
        tries, wait = 0, 0
    end
    if payload.id == way_id then
        way_from = if type(payload.from) == "number" then payload.from else 0
    end
end
pcall(vise.events.on, "off_the_rails:way", on_way)

vise.on_tick(function(dt: number)
    local ok, err = pcall(step, dt)
    if not ok then
        log("station icons stopped: " .. tostring(err))
        tries = TRIES
    end
end)

vise.on_unload(function(reason: string)
    if reason ~= "shutdown" then
        pcall(clear)
    end
end)
