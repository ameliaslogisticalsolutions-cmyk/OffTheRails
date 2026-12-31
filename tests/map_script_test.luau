-- The script of the map without VISE. run.sh puts it where SCRIPT() is.
local vise: any
local handlers, tick, blips, nextid, removed = {}, nil, {}, 1, 0
local fail_dot = false
vise = {
  log = function(t) print("log", t) end,
  events = { on = function(n, f) handlers[n] = f end },
  on_tick = function(f) tick = f end, on_unload = function(f) end,
  gameui = { map = { sprite_add = function(n, o) print("sprite", n, o.image) return 5 end, style_add = function(n, o) if o.size and (o.size < 0.5 or o.size > 2) then return nil, "invalid_arg" end return n:find("_way") and 77 or 66 end, style_remove = function() end, sprite_remove = function() end },
             text_key = function(n) return n == "Train route" and 8 or 9 end, text_key_release = function() end },
  native = { available = function() return true end, call = function(name, sig, ...)
     local a = { ... }
     if name == "MAP::BLIP_ADD_FOR_COORDS" then nextid += 1 blips[nextid] = { style = a[1], x = a[2], y = a[3] } return nextid end
     if name == "MAP::REMOVE_BLIP" then local id = buffer.readi32(a[1], 0) assert(blips[id], "removed twice") blips[id] = nil removed += 1 return end
     if name == "MAP::_BLIP_SET_TEXT_BY_HASH" then blips[a[1]].text = a[2] return end
     if name == "MAP::BLIP_ADD_MODIFIER" then assert(sig == "i32,u32->b") blips[a[1]].modifier = a[2] return true end
     if name == "MAP::GET_BLIP_COORDS" then local b = blips[a[1]] if b then return b.x, b.y, 20 end return 0, 0, 0 end
  end },
}
SCRIPT()
local function run(n) for _ = 1, n do tick(0.1) end end
local function dots() local c, first = 0, nil for id, b in blips do if b.style == 77 then c += 1 if not first or b.x < first then first = b.x end end end return c, first end
local function send(t) handlers["off_the_rails:way"](t) end
run(100); assert((dots()) == 0)
local n = 0 for _ in blips do n += 1 end print("stations", n) assert(n == 25)
send('{"id":3,"from":0,"points":"10,1;20,2;-30,3;40,-4;50,5;60,6;70,7;"}') run(20)
assert((dots()) == 7)
for _, b in blips do
  if b.style == 77 then assert(b.text == 8 and b.modifier == 0x9048DBB1) else assert(b.text == 9 and b.modifier == nil) end
end
send('{"id":3,"from":2}') run(5) assert((dots()) == 5)
send('{"id":3,"from":2,"points":"10,1;20,2;-30,3;40,-4;50,5;60,6;70,7;"}') run(5) assert((dots()) == 5)
send({ payload = { id = 4, from = 1, points = "1,1;2,2;3,3;" } }) run(5) assert((dots()) == 2)
handlers["off_the_rails:stations"]('{"show":false}') run(60) assert((dots()) == 2)
n = 0 for _ in blips do n += 1 end assert(n == 2)
send('{"id":0}') run(5) assert((dots()) == 0)
handlers["off_the_rails:stations"]('{"show":true}') run(400)
n = 0 for _ in blips do n += 1 end assert(n == 25)
send('{"id":6,"from":0,"points":"1,1;2,2;"}') run(3) for id, b in blips do if b.style == 77 then blips[id] = nil end end run(60) assert((dots()) == 2)
print("all passed")
