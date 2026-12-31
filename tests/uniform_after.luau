-- The end of the test: see uniform_before.luau.
local bad = 0
local function check(what: string, ok: boolean)
    print(if ok then "ok   " .. what else "FAIL " .. what)
    if not ok then bad += 1 end
end
local function wear(what: string, seconds: number?)
    said = {}
    handlers["off_the_rails:uniform"]('{"wear":"' .. what .. '"}')
    for _ = 1, math.ceil((seconds or 2) * 10) do tick(0.1) end
end
local function has(item: string): boolean
    return table.find(wears[ME], "0x44E21C90" .. item) ~= nil
end
wear("track")
check("a worker's clothes on the player's own body", has("C0000009") and has("B0000001") and not has("B0000009") and not there)
check("and not with the worker's build", has("D0000001") and not has("D0000009"))
wear("own")
check("own clothes back, and nothing asked for any more", has("A0000001") and not has("C0000009") and requests == 0)
wear("vest")
check("the vest goes over them", has("A0000001") and has("CCA1DBF9"))
wear("save")
check("saved for Jason only", storage["shift_B7431D4F0C0A634F"] ~= nil and storage["shift_A6B910D64A400959"] == nil)
wears[ME] = { "0x44E21C90B0000002", "0x44E21C90D0000001", "0x44E21C90A0000001" } -- a haircut, and no vest
loaded["0x44E21C90B0000002"] = true
wear("shift")
check("the shift uniform, with the new hair", has("CCA1DBF9") and has("B0000002") and not has("B0000001"))
loaded["0x44E21C90CCA1DBF9"] = nil
wears[ME] = { "0x44E21C90B0000002", "0x44E21C90D0000001", "0x44E21C90A0000001" }
wear("shift", 7)
check("not half dressed when a piece is missing", not has("CCA1DBF9") and #wears[ME] == 3 and #said == 1)
wear("vest")
check("no vest, and it says so", #said == 1 and #wears[ME] == 3)
wears[ME] = table.clone(wears[THEM])
wear("track")
wear("save")
requests = 0
loaded["0x44E21C90C0000009"], loaded["0x44E21C90B0000009"] = nil, true
wears[ME] = { "0x44E21C90B0000002", "0x44E21C90D0000001", "0x44E21C90A0000001" }
wear("shift")
check("a worker's clothes are asked for again", has("C0000009") and has("B0000002"))
local old = storage["shift_B7431D4F0C0A634F"]
storage["shift_B7431D4F0C0A634F"] = {
    all = { "0x44E21C90B0000001", "0x44E21C90D0000009", "0x44E21C90C0000009" },
    clothes = { "0x44E21C90D0000009", "0x44E21C90C0000009" },
    model = old.model,
    outfit = old.outfit,
}
wears[ME] = { "0x44E21C90B0000002", "0x44E21C90D0000001", "0x44E21C90A0000001" }
wear("shift")
check("one saved with someone's build is put on without it", has("C0000009") and has("D0000001") and not has("D0000009"))
me_model = LUCIA_M
wear("shift")
check("Lucia has her own, a driver's until she saves one", their_model == "0xE9F3537086D0599A" and has("C0000009"))
wear("save")
check("saved for Lucia too", storage["shift_A6B910D64A400959"] ~= nil)
me_model = "0x1234567812345678"
wear("vest")
check("someone else is refused, and it says why", #said == 1 and string.find(said[1], "own model", 1, true) ~= nil)
other_lucia = me_model
wear("vest")
check("another model that the game has for Lucia is her", #said == 1 and string.find(said[1], "own model", 1, true) == nil)
unload("reload")
check("nothing is left over", live == 0)
print(if bad == 0 then "all passed" else "FAILED")
