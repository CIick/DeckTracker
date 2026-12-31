-- The deck tracker overlay. This is built into the DLL. To try changes in a running game, save a copy
-- in %LOCALAPPDATA%\DeckTracker; it is used instead, and loaded again whenever it is saved.
--
-- draw.rect(x, y, w, h, colour, rounding?)     draw.text(text, x, y, size, colour, clipWidth?)
-- draw.image(file, x, y, w, h, tint)           draw.textWidth(text, size)
-- getMessage() is the tracker's latest message, or nil. Colours are 0xRRGGBBAA.
-- getMouse() is the mouse's x, y, or nothing when it is not over the game.
-- getSettings() is where the menu of the game's settings page is, x, y, w, h in fractions of the frame,
-- or nothing when that page is closed.
-- takeClicks(x, y, w, h, pass?) keeps left clicks there from the game for this frame, or with pass only
-- tells of them; getClick() returns the x, y of one. pasteCode() hands the clipboard to the tracker as a deck code,
-- importDeck() has it make my deck like that, copyText(text) fills the clipboard. isPastePressed() is for Ctrl+V.
-- getDesign() and setDesign(id) are the word in design.txt. isAltHeld().
-- report(text) adds a line to log.txt.
--
-- There are 40 designs for showing the deck, made with add(...) below. The page that
-- picks one opens with a button on the game's own settings page (Escape).

-- Everything below is laid out for a 600 pixel high window. These scale it to the real one.
local s, W = 1, 800 -- the scale, and the width of the frame in those units
local ox, oy = 0, 0 -- where 0, 0 is; elsewhere only for the design page

local function image(file, x, y, w, h, alpha)
	return draw.image(file, (ox + x) * s, (oy + y) * s, w * s, h * s, 0xFFFFFF00 + math.floor((alpha or 1) * 255 + 0.5))
end

-- A piece of the game's own art, which the tracker makes ready.
local function art(name, x, y, w, h)
	return image("book/" .. name .. ".png", x, y, w, h)
end

-- Colours that stand for a part of a panel are drawn with the game's art for it: `file` is stretched,
-- `plate` has ends that keep their shape. Without the art it is the plain colour.
local SKINS = {}

local function skinned(skin, x, y, w, h)
	if skin.plate then
		local cap = math.min(h / 4, w / 2, 5)
		return art(skin.plate .. "_L", x, y, cap, h)
			and art(skin.plate .. "_M", x + cap, y, w - cap * 2, h)
			and art(skin.plate .. "_R", x + w - cap, y, cap, h)
	end
	local file = if skin.tall and h > 60 then skin.tall else skin.file
	return draw.image(`book/{file}.png`, (ox + x) * s, (oy + y) * s, w * s, h * s, skin.tint or 0xFFFFFFFF)
end

local function rect(x, y, w, h, colour, rounding)
	local skin = SKINS[colour]
	if skin and w > 0 and h > 0 and skinned(skin, x, y, w, h) then
		return
	end
	draw.rect((ox + x) * s, (oy + y) * s, math.max(0, w * s), math.max(0, h * s), colour, (rounding or 0) * s)
end

local function text(value, x, y, size, colour, clip)
	draw.text(tostring(value), (ox + x) * s, (oy + y) * s, size * s, colour, if clip then clip * s else nil)
end

local function textWidth(value, size)
	return draw.textWidth(tostring(value), size * s) / s
end

local SCHOOLS = {
	Fire = 0xA8321EFF, Ice = 0x3A7FB5FF, Storm = 0x6A3FA0FF, Myth = 0xA88A1EFF, Life = 0x3F8A3AFF,
	Death = 0x4A4450FF, Balance = 0xA0673AFF, Star = 0x9A8A3AFF, Sun = 0xB8761EFF, Moon = 0x5A6A9AFF,
	Shadow = 0x3A2A4AFF,
}
local LIGHT = { -- the same as text
	Fire = 0xFF9C80FF, Ice = 0x9CD4FFFF, Storm = 0xD9B8FFFF, Myth = 0xFFE069FF, Life = 0x9CEB8FFF,
	Death = 0xCFC6D8FF, Balance = 0xF0BE90FF,
}
local WHITE, GREY, GOLD, PALE = 0xFFFFFFFF, 0xA8A29AFF, 0xF5C542FF, 0xDDEFFFFF
local BODY, NAVY, SLATE, BLUE, AMBER = 0x1C1D22F2, 0x1B3358F2, 0x2A2B31F2, 0x2B4470FF, 0x8A6A1CFF
local STRIPE, TABLE, SHEET = 0x292B33F2, 0x0E1B30F2, 0x0B0C10F0
local SPENT, STRIKE, SHADE, GLOW = 0xA8A29AFF, 0x99999CFF, 0x000000A0, 0xFFFFFF28
local NO_SCHOOL, USED = 0x3A5A8AFF, 0x3A3B40FF
local YELLOW = 0xFFFF00FF -- the game's button text

SKINS[BODY] = { file = "leather_row", tall = "leather" }
SKINS[STRIPE] = { file = "leather_row", tint = 0xB4B4B4FF }
SKINS[SHEET] = { file = "leather" }
SKINS[NAVY] = { plate = "red_rest" }
SKINS[AMBER] = { plate = "red_over" }
SKINS[SLATE] = { plate = "black" }
SKINS[TABLE] = { plate = "black" }
SKINS[BLUE] = { plate = "blue" }
SKINS[GOLD] = { file = "gold_side" }
SKINS[USED] = { file = "cloth", tint = USED }
SKINS[NO_SCHOOL] = { file = "cloth", tint = NO_SCHOOL }
for name, colour in SCHOOLS do
	SKINS[colour] = { file = "cloth_" .. name }
end
for _, name in { "Balance", "Moon", "Star", "Sun" } do -- too light for white numbers
	SKINS[SCHOOLS[name]].tint = 0x9C9C9CFF
end

-- Between the friends button and the portraits on the name plates.
local TOP, BOTTOM = 60, 474
local LEFT_TOP, LEFT_BOTTOM = 78, 460 -- between the enemy name plates and the health globe
local BAR, EDGE, WIDTH = 16, 3, 132
-- While I pick a card the game lays my hand across the middle: with seven cards and the deck beside them it
-- reaches this far from the centre. LANE is the width left for a panel at either side of it.
local HAND, LANE = 267, 132
local FLOOR = 600 -- the bottom of the frame, or of the page a design is tried on
local CARD_W, CARD_H = 128, 196 -- the whole card shown for the spell under the mouse
local READABLE = 12 -- pixels; smaller text is a last resort

-- What the tracker says -------------------------------------------------------------------------------

local function split(field)
	return if field and field ~= "" then string.split(field, "|") else {}
end

local fontLines = {} -- they never change, so each is read once

local function parse(message)
	local state = { cards = {}, side = {}, foes = {}, slots = {}, drawn = {}, fonts = {}, pips = 0, power = 0, shadow = 0, planning = true }
	for _, line in string.split(message, "\n") do
		local f = string.split(line, "\t")
		local kind = f[1]
		if kind == "deck" then
			state.name, state.wins, state.losses = f[2], tonumber(f[3]), tonumber(f[4])
		elseif kind == "round" then
			state.round = f[2]
		elseif kind == "count" then
			state.hand, state.left, state.total = f[2], tonumber(f[3]), tonumber(f[4])
		elseif kind == "pips" then
			state.pips, state.power, state.shadow, state.school = tonumber(f[2]), tonumber(f[3]), tonumber(f[4]), f[5]
		elseif kind == "phase" then
			state.planning = f[2] == "planning"
		elseif kind == "card" then
			local pips, shadow = string.match(f[2], "^(%d+)%+?(%d*)$")
			table.insert(state.cards, {
				cost = f[2], name = f[3], school = f[4], art = f[5], left = tonumber(f[6]), total = tonumber(f[7]),
				chance = f[8], pictures = split(f[9]), kind = f[10], icon = f[11],
				pips = tonumber(pips) or 0, shadow = tonumber(shadow) or 0, x = f[2] == "X",
			})
		elseif kind == "drawn" then
			for n = 2, #f do
				table.insert(state.drawn, state.cards[tonumber(f[n])])
			end
		elseif kind == "side" then -- the side deck, which is drawn from with the Draw button
			state.sideLeft, state.sideTotal = tonumber(f[2]), tonumber(f[3])
		elseif kind == "sidecard" then
			table.insert(state.side, {
				cost = f[2], name = f[3], school = f[4], art = f[5], left = tonumber(f[6]), total = tonumber(f[7]),
				chance = f[8], pictures = split(f[9]), kind = f[10], icon = f[11],
			})
		elseif kind == "foe" then
			table.insert(state.foes, { name = f[2], casts = {} })
		elseif kind == "cast" then
			table.insert(state.foes[#state.foes].casts,
				{ cost = f[2], name = f[3], school = f[4], art = f[5], left = tonumber(f[6]), pictures = split(f[7]),
					kind = f[8], icon = f[9] })
		elseif kind == "font" and fontLines[line] then
			state.fonts[f[2]] = fontLines[line]
		elseif kind == "font" then -- name, height of a line, and each letter's space before, ink, space after
			local font = { height = tonumber(f[3]), letters = {} }
			for i, widths in string.split(f[4], " ") do
				local parts = string.split(widths, ",")
				font.letters[i + 31] = { tonumber(parts[1]), tonumber(parts[2]), tonumber(parts[3]) }
			end
			state.fonts[f[2]] = font
			fontLines[line] = font
		elseif kind == "code" then -- the page for importing a deck: my deck, what came of the last thing done there,
			state.code, state.mine = f[2], f[3]
		elseif kind == "desk" then
			state.desk = { state = f[2], text = f[3] }
		elseif kind == "pasted" then -- the code that was pasted, and the cards in it, or in my deck without one
			state.pasted = f[2]
		elseif kind == "slot" then
			table.insert(state.slots, { part = f[2], cost = f[3], name = f[4], school = f[5], copies = tonumber(f[6]),
				have = tonumber(f[7]), pictures = split(f[8]), kind = f[9], icon = f[10] })
		elseif kind == "idle" then -- not in a duel; the rest is for the design page
			state.idle = true
		elseif kind == "counter" then -- the place of one of the game's own windows, in fractions
			state.counter = { tonumber(f[2]), tonumber(f[3]), tonumber(f[4]), tonumber(f[5]) }
		end
	end
	return state
end

-- Shared parts ----------------------------------------------------------------------------------------

local state -- the parsed message
local mouse -- where the mouse is, or nil
local hovered -- the spell under the mouse in this frame, and where to put its card
local memory = {} -- what a design keeps between frames; emptied when another is picked

local function school(card)
	return SCHOOLS[card.school] or NO_SCHOOL
end

local function light(card)
	return LIGHT[card.school] or WHITE
end

local function over(x, y, w, h)
	return mouse ~= nil and mouse.x >= x and mouse.x < x + w and mouse.y >= y and mouse.y < y + h
end

local function round(value)
	return math.floor(value + 0.5)
end

local function filter(list, keep)
	local out = {}
	for _, item in list do
		if keep(item) then
			table.insert(out, item)
		end
	end
	return out
end

local function isLeft(card)
	return card.left > 0
end

local function copies(cards)
	local n = 0
	for _, card in cards do
		n += card.left
	end
	return n
end

local function centred(value, x, y, w, size, colour)
	text(value, x + (w - textWidth(value, size)) / 2, y, size, colour)
end

local function rightAligned(value, right, y, size, colour)
	text(value, right - textWidth(value, size), y, size, colour)
end

-- The largest size up to this one at which the text fits the width.
local function fitted(value, size, w)
	return math.min(size, size * w / math.max(0.01, textWidth(value, size)))
end

local function header(value, x, y, w, size, h, colour)
	h = h or BAR
	size = fitted(value, (size or 9) + 1, w - 10)
	rect(x, y, w, h, colour or NAVY)
	centred(value, x, y + (h - size) / 2 - 0.5, w, size, YELLOW)
end

-- A thin gold frame just outside a box.
local function frame(x, y, w, h)
	art("gold_side", x - 2, y - 2, 2, h + 4)
	art("gold_side", x + w, y - 2, 2, h + 4)
	art("gold_top", x, y - 2, w, 2)
	art("gold_top", x, y + h, w, 2)
end

local function record()
	local games = state.wins + state.losses
	local rate = if games > 0 then string.format(" (%d%%)", 100 * state.wins / games + 0.5) else ""
	return `{state.wins}-{state.losses}{rate}`
end

-- The left of a panel this wide at the right edge.
local docked, dockedBottom = 0, 0 -- where the panel is, to see if the hand reaches it
local function dock(w)
	docked, dockedBottom = W - w - EDGE, BOTTOM
	return docked
end

local function fit(w)
	return math.min(w, LANE)
end

-- For a design with two columns, and this many lines: nil if there is room for both beside the hand, "rows"
-- if one column is still readable, or else "names". The last is only while my hand is on screen.
local function slim(w, lines)
	if w <= LANE then
		return nil
	elseif lines <= 32 then
		return "rows"
	end
	return if state.planning then "names" else nil
end

-- The two bars above the deck. foot() closes the panel. Returns where the panel starts from the left, and from the top.
local function panel(w)
	local x = dock(w)
	header(state.name, x, TOP, w, 9.5)
	header(`Round {state.round}   {record()}`, x, TOP + BAR, w)
	return x, TOP + BAR * 2
end

local function foot(x, y, w)
	header(`Hand {state.hand}    Deck {state.left}/{state.total}`, x, y, w)
	frame(x, TOP, w, y + BAR - TOP)
	dockedBottom = y + BAR
end

-- How many rows of this height fit in a panel, beside `extra` for other things.
local function fitting(h, extra)
	return (BOTTOM - TOP - BAR * 3 - (extra or 0)) // h
end

local function oneCopy()
	return `1 copy = {if state.left > 0 then round(100 / state.left) else 0}% to draw next`
end

-- Chance that at least one of so many copies is among the next few cards drawn.
local function odds(n, draws)
	local miss = 1
	for i = 0, (draws or 1) - 1 do
		local cards = state.left - i
		if cards > 0 then
			miss *= math.max(0, cards - n) / cards
		end
	end
	return round(100 * (1 - miss)) .. "%"
end

local ROLE_OF = { Damage = "Attacks", AOE = "Attacks", Charm = "Blades", Jinx = "Traps", Ward = "Shields", Heal = "Heals" }

-- Notes the spell if the mouse is on it. Its card is shown to the left of `from`.
local function hover(card, x, y, w, h, from)
	if over(x, y, w, h) then
		hovered = { card = card, y = y, h = h, from = from or x }
		return true
	end
	return false
end

-- A card for a spell there is no picture of, on the game's empty card for its school.
local function plainCard(card, x, y)
	rect(x + 6, y + 26, CARD_W - 12, 96, SHEET)
	if card.icon and card.icon ~= "" then
		image(card.icon, x + 8, y + 18, 112, 112) -- the frame covers what sticks out
	end
	if not (SCHOOLS[card.school] and art("blank_" .. card.school, x, y, CARD_W, CARD_H)) and not art("blank", x, y, CARD_W, CARD_H) then
		rect(x, y, CARD_W, 24, school(card))
		rect(x, y + 122, CARD_W, CARD_H - 122, BODY)
	end
	local size = fitted(card.name, 14, CARD_W - 14)
	centred(card.name, x, y + 14.5 - size / 2, CARD_W, size, WHITE)
	centred(card.cost, x + 3, y + 31, 28, fitted(card.cost, 14, 22), YELLOW)
	if SCHOOLS[card.school] then
		art("emblem_" .. card.school, x + 101, y + 28, 23, 23)
	end
	local role = ROLE_OF[card.kind] or "Utility"
	art("job_" .. role, x + 100, y + 99, 23, 23)
	centred(if SCHOOLS[card.school] then card.school else "Spell", x, y + 138, CARD_W, 14, WHITE)
	centred(role, x, y + 158, CARD_W, 14, WHITE)
end

local function drawHovered()
	local files = hovered.card.pictures
	local gap = 4
	local w = math.max(1, #files) * (CARD_W + gap)
	local x = hovered.from - w
	if x < gap then
		x = math.min(hovered.from + 150, W - w)
	end
	local lowest = if state.counter then state.counter[2] * 600 else FLOOR -- not over my hand
	local y = math.clamp(hovered.y + (hovered.h - CARD_H) / 2, gap, math.max(gap, lowest - CARD_H - gap))
	if #files == 0 then
		return plainCard(hovered.card, x, y)
	end
	for _, file in files do
		image(file, x, y, CARD_W, CARD_H)
		x += CARD_W + gap
	end
end

-- One spell: cost, name, art, chance to draw it next, copies. Options leave parts out.
local PLAIN = {}
local function row(card, x, y, w, h, o)
	o = o or PLAIN
	local gone = card.left == 0
	local ink = if gone then GREY else WHITE
	local size = h * (o.text or 0.5)
	local textY = y + (h - size) / 2 - 0.5
	local costW = math.max(h * 0.95, size * 1.25)
	local countW = if o.noCount then 0 else math.max(h * 0.72, size * 0.9)

	rect(x, y, w, h, BODY)
	if not o.noArt then
		local artW = math.min((w - costW) * 0.7, h * 4)
		local tint = if gone then 0x50505090 else 0xFFFFFF00 + round((o.artAlpha or 1) * 255)
		draw.image(card.art, (ox + x + w - countW - artW) * s, (oy + y) * s, artW * s, (h - 1) * s, tint)
	end
	rect(x, y, costW, h - 1, school(card))
	if gone then
		rect(x, y, costW, h - 1, SHADE)
	end
	centred(card.cost, x, textY, costW, size, ink)

	local right = x + w - countW
	if not o.noCount then
		rect(right, y, countW, h - 1, 0x00000070)
		centred(card.left, right, textY, countW, size, if gone then GREY else GOLD)
	end
	if card.chance and not o.noChance then
		local small = size * 0.84
		local chip = textWidth("100%", small) + 2
		rect(right - chip, y, chip, h - 1, 0x101116C8)
		rightAligned(card.chance .. "%", right - 1, y + (h - small) / 2 - 0.5, small, if gone then GREY else PALE)
		right -= chip
	end
	-- a long name shrinks a little before it is cut off
	local room = right - x - costW - 4
	local nameSize = math.max(size * 0.8, fitted(card.name, size, room))
	text(card.name, x + costW + 3, textY + (size - nameSize) / 2, nameSize, ink, room + 0.5)
	if hover(card, x, y, w, h, o.from) then
		rect(x, y, w, h - 1, GLOW)
	end
end

-- Rows down each column in turn. Returns the bottom.
local function columns(cards, x, y, w, n, h, o)
	local per = math.max(1, math.ceil(#cards / n))
	local columnW = (w - 2 * (n - 1)) / n
	for i, card in cards do
		row(card, x + (i - 1) // per * (columnW + 2), y + (i - 1) % per * h, columnW, h, o)
	end
	return y + per * h
end

-- Square art with the cost in the corner, and the copies if there are several.
local function tile(card, x, y, w, h, from, plain)
	local gone = card.left == 0
	rect(x, y, w - 1, h - 1, school(card))
	if gone then -- dark, but still clear enough to tell which spell it is
		rect(x, y, w - 1, h - 1, SHADE)
	end
	draw.image(card.icon or card.art, (ox + x + 1) * s, (oy + y + 1) * s, (w - 3) * s, (h - 3) * s, if gone then 0x868686FF else 0xFFFFFFFF)
	if not plain then
		local size = math.min(8, h * 0.42)
		rect(x, y, textWidth(card.cost, size) + 3, size, 0x000000C0)
		text(card.cost, x + 1.5, y - 0.5, size, if gone then GREY else WHITE)
		if card.left > 1 then
			local label = "x" .. card.left
			local labelW = textWidth(label, size) + 3
			rect(x + w - 1 - labelW, y + h - 1 - size, labelW, size, 0x000000C0)
			text(label, x + w - labelW + 0.5, y + h - 1.5 - size, size, GOLD)
		end
	end
	if hover(card, x, y, w, h, from) then
		rect(x, y, w - 1, h - 1, 0xFFFFFF40)
	end
end

-- Which of these the mouse opened. It stays open while the mouse is on the list it brought out.
local function opened(openers)
	local box = memory.box
	local at
	for _, opener in openers do
		if over(opener.x, opener.y, opener.w, opener.h) then
			at = opener.key
		end
	end
	if at then
		memory.open, memory.box = at, nil
	elseif not (box and over(box[1], box[2], box[3], box[4])) then
		memory.open = nil
	end
	for _, opener in openers do
		if opener.key == memory.open then
			return opener
		end
	end
	return nil
end

-- A list of full rows to the left of `from`.
local function flyout(cards, title, from, y)
	local h, w, per = 17, 150, 24
	local n = math.ceil(#cards / per)
	local rows = math.min(per, #cards)
	local x = from - n * w - 2
	y = math.clamp(y, 58, FLOOR - 10 - BAR - rows * h)
	header(title, x, y, n * w, 9)
	for i, card in cards do
		row(card, x + (i - 1) // per * w, y + BAR + (i - 1) % per * h, w - 1, h, { text = 0.56, noChance = true, from = x })
	end
	frame(x, y, n * w, rows * h + BAR)
	memory.box = { x, y - 4, n * w + 6, rows * h + BAR + 8 }
end

-- A design may slide things: moves towards the target a little each frame.
local function ease(key, target, rate)
	local at = memory[key]
	memory[key] = if at == nil or math.abs(target - at) < 0.002 then target else at + (target - at) * (rate or 0.2)
	return memory[key]
end

local COSTS = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "X" }

local function costKey(card)
	if card.x or not tonumber(card.pips) or card.cost == "?" then
		return "X"
	end
	return tostring(math.min(10, card.pips + card.shadow)) -- the few dearer than ten sit with the tens
end

local function byCost()
	local groups = {}
	for column, key in COSTS do
		local cards = filter(state.cards, function(card)
			return costKey(card) == key
		end)
		if #cards > 0 then
			table.insert(groups, { key = key, column = column, cards = cards, label = `{key} {if key == "1" then "pip" else "pips"}` })
		end
	end
	return groups
end

local ROLES = {
	{ key = "Attacks", colour = 0x8E2F2FFF }, { key = "Blades", colour = 0xA8741EFF },
	{ key = "Traps", colour = 0x7A3F94FF }, { key = "Shields", colour = 0x33679AFF },
	{ key = "Heals", colour = 0x3F8A3AFF }, { key = "Utility", colour = 0x4C5566FF },
}
for _, role in ROLES do
	SKINS[role.colour] = SKINS[role.colour] or { file = "cloth", tint = role.colour }
end

local function byRole(onlyLeft)
	local groups = {}
	for _, role in ROLES do
		local cards = filter(state.cards, function(card)
			return (ROLE_OF[card.kind] or "Utility") == role.key and (not onlyLeft or card.left > 0)
		end)
		if #cards > 0 then
			table.insert(groups, { key = role.key, colour = role.colour, cards = cards })
		end
	end
	return groups
end

-- The game's picture for what a spell does.
local function jobIcon(group, x, y, size)
	return art("job_" .. group.key, x, y, size, size)
end

-- One line per job: copies left and the chance to draw one next. Returns the bottom.
local function roleLines(x, y, w)
	for _, group in byRole() do
		local n = copies(group.cards)
		rect(x, y, w, 18, BODY)
		rect(x, y, 18, 17, group.colour)
		jobIcon(group, x + 1.5, y + 1, 15)
		text(group.key, x + 21, y + 2.5, 10.5, WHITE)
		centred(n, x + 72, y + 2.5, 22, 10.5, GOLD)
		rightAligned(odds(n), x + w - 5, y + 2.5, 10.5, PALE)
		y += 18
	end
	return y
end

-- Names set like words in a paragraph, under a heading for each group or beside its cost.
local function layFlow(groups, w, size, headings)
	local out = {}
	local x, y = 0, 0
	local line = size * 1.22
	local indent = if headings == "beside" then 15 else 0
	for _, group in groups do
		if x > 0 then
			y += line * (if headings == "beside" then 1.12 else 1)
		end
		table.insert(out, { group = group, y = y })
		if headings == "above" then
			y += 13
		end
		x = indent
		for _, card in group.cards do
			local label = if card.left > 1 then ` x{card.left}` else ""
			local before = if headings == "above" then textWidth(card.cost, size * 0.8) + 1.5 else 0
			local width = before + textWidth(card.name .. label, size)
			if x > indent and x + width > w - 4 then
				x = indent
				y += line
			end
			table.insert(out, { card = card, x = x, y = y, w = width, before = before, label = label })
			x += width + size * 0.75
		end
	end
	return out, y + line
end

-- Sizes the names to fill the space. Measuring every name at every size costs too much to do each
-- frame, so the layout is kept until something it depends on changes.
local flows = {}
local function flowLayout(key, groups, w, height, headings)
	key = `{key} {w} {height} {s}`
	local kept = flows[key]
	if kept and kept.state == state then
		return kept
	end
	local size = 11
	local out, h = layFlow(groups, w, size, headings)
	while h > height and size > 4 do
		size -= 0.25
		out, h = layFlow(groups, w, size, headings)
	end
	kept = { state = state, out = out, h = h, size = size }
	flows[key] = kept
	return kept
end

local function flow(key, groups, x, y, w, bottom, headings, bare)
	local kept = flowLayout(key, groups, w, bottom - y, headings)
	local size, line = kept.size, kept.size * 1.22
	if not bare then
		rect(x, y, w, kept.h + 2, BODY)
	end
	for _, item in kept.out do
		local card, at = item.card, y + item.y
		if not card then
			local group = item.group
			if headings == "above" then
				local n = copies(group.cards)
				rect(x, at, w, 12, group.colour)
				jobIcon(group, x + 1, at, 12)
				text(`{group.key}  {n}`, x + 15, at + 1.2, 9, WHITE)
				rightAligned(odds(n), x + w - 3, at + 1.2, 9, GOLD)
			elseif headings == "beside" then
				rect(x, at, 13, size * 1.2, BLUE)
				centred(group.key, x, at + 1, 13, size, WHITE)
			end
			continue
		end
		local gone = card.left == 0
		local left = x + 3 + item.x
		local nameX = left + item.before
		if item.before > 0 then
			text(card.cost, left, at + 1 + size * 0.17, size * 0.8, if gone then SPENT else 0xB9BCC6FF)
		end
		text(card.name, nameX, at + 1, size, if gone then SPENT else light(card))
		if gone then
			rect(nameX, at + 1 + size * 0.55, textWidth(card.name, size), 0.7, STRIKE)
		elseif item.label ~= "" then
			text(item.label, nameX + textWidth(card.name, size), at + 1, size, GOLD)
		end
		if hover(card, left, at, item.w + size * 0.5, line, x) then
			rect(left - 1, at, item.w + 2, line, GLOW)
		end
	end
	return y + kept.h + 2
end

-- A name on one or two lines, for tiles.
local function stackedName(card, x, y, w, h, size, two, ink)
	local words = string.split(card.name, " ")
	local first, second = card.name, ""
	if two and #words > 1 then
		local half = math.ceil(#words / 2)
		first, second = table.concat(words, " ", 1, half), table.concat(words, " ", half + 1)
	end
	local lines = if second ~= "" then 2 else 1
	size = math.min(size, (h - 1) / lines, fitted(first, size, w - 4), if lines == 2 then fitted(second, size, w - 4) else size)
	y += (h - lines * size) / 2 - 1
	centred(first, x, y, w, size, ink)
	if lines == 2 then
		centred(second, x, y + size, w, size, ink)
	end
end

-- The designs ---------------------------------------------------------------------------------------------

local designs, byId = {}, {}
local function add(id, name, about, paint)
	local design = { id = id, name = name, about = about, paint = paint }
	table.insert(designs, design)
	byId[id] = design
end

local GROUPS = {
	A = "Show everything", B = "Group it", C = "Show less", D = "Point to see more", E = "Take turns",
	F = "Somewhere else", G = "Combined",
}

-- A. Show everything

local function paragraph()
	local w = fit(190)
	local x, y = panel(w)
	header(oneCopy(), x, y, w, 8.5)
	foot(x, flow("cost", byCost(), x, y + BAR, w, BOTTOM - BAR, "beside"), w)
end

add("A1", "Classic", "One row per spell. Rows shrink until they all fit, so a wide deck gets very small.", function()
	local x, y = panel(WIDTH)
	local h = math.min(20, (BOTTOM - y - BAR) / #state.cards)
	foot(x, columns(state.cards, x, y, WIDTH, 1, h), WIDTH)
end)

add("A2", "Text fills the row", "The classic panel without art or spent cards, so each name can use its row's full height.", function()
	local w, x, y = WIDTH, panel(WIDTH)
	local cards = filter(state.cards, isLeft)
	local h = math.min(20, (BOTTOM - y - BAR * 2) / math.max(1, #cards))
	local size = math.min(10, h * 1.02)
	header(oneCopy(), x, y, w, 8.5)
	y += BAR
	for i, card in cards do
		local textY = y + (h - size) / 2
		rect(x, y, w, h, if i % 2 == 0 then BODY else STRIPE)
		rect(x, y, 14, h, school(card))
		centred(card.cost, x, textY, 14, fitted(card.cost, size, 13), WHITE)
		text(card.name, x + 17, textY, size, WHITE, w - 28)
		if card.left > 1 then
			text("x" .. card.left, x + w - 12, textY, size, GOLD)
		end
		if hover(card, x, y, w, h) then
			rect(x, y, w, h, 0xFFFFFF30)
		end
		y += h
	end
	foot(x, y, w)
end)

add("A3", "Two full columns", "The classic rows, over two columns.", function()
	local how = slim(266, #state.cards)
	if how == "names" then
		return paragraph()
	end
	local w, n = if how then LANE else 266, if how then 1 else 2
	local x, y = panel(w)
	local h = math.min(20, (BOTTOM - y - BAR) / math.ceil(#state.cards / n))
	foot(x, columns(state.cards, x, y, w, n, h, { text = 0.62, from = x }), w)
end)

local function twoSlimColumns()
	local how = slim(190, #state.cards)
	if how == "names" then
		return paragraph()
	end
	local w, n = if how then LANE else 190, if how then 1 else 2
	local x, y = panel(w)
	local per = math.ceil(#state.cards / n)
	local h = math.min(17, (BOTTOM - y - BAR * 2) / per)
	local columnW, costW = w / n, 12
	local size = math.min(9.5, h * 0.72)
	header(oneCopy(), x, y, w, 8.5)
	y += BAR
	for i, card in state.cards do
		local cx, cy = x + (i - 1) // per * columnW, y + (i - 1) % per * h
		local gone = card.left == 0
		local ink = if gone then GREY else WHITE
		local textY = cy + (h - size) / 2 - 0.5
		rect(cx, cy, columnW, h, BODY)
		rect(cx, cy, costW, h - 1, school(card))
		if gone then
			rect(cx, cy, costW, h - 1, SHADE)
		end
		centred(card.cost, cx, textY, costW, fitted(card.cost, size, costW - 1), ink)
		local nameSize = fitted(card.name, size, columnW - costW - 4 - (if card.left > 1 then 11 else 0))
		text(card.name, cx + costW + 2, textY + (size - nameSize) / 2, nameSize, ink)
		if card.left > 1 then
			text("x" .. card.left, cx + columnW - 12, textY, size, GOLD)
		end
		if hover(card, cx, cy, columnW, h, x) then
			rect(cx, cy, columnW - 1, h - 1, GLOW)
		end
	end
	foot(x, y + per * h, w)
end
add("A4", "Two slim columns", "Two columns of cost and name only. Copies show only above one.", twoSlimColumns)

add("A5", "Art tiles", "Five pictures across, with cost and copies. Point at one for its card.", function()
	local n = 5
	local w = fit(135)
	local size = w / n
	local x, y = panel(w)
	local rows = math.ceil(#state.cards / n)
	local h = math.min(size, (BOTTOM - y - BAR) / rows)
	for i, card in state.cards do
		tile(card, x + (i - 1) % n * size, y + (i - 1) // n * h, size, h, x)
	end
	foot(x, y + rows * h, w)
end)

add("A6", "Named tiles", "Art tiles with the name printed across them.", function()
	local w = fit(200)
	local n = math.max(2, w // 42)
	local tileW = w / n
	local x, y = panel(w)
	local rows = math.ceil(#state.cards / n)
	local h = math.min(32, (BOTTOM - y - BAR) / rows)
	for i, card in state.cards do
		local tx, ty = x + (i - 1) % n * tileW, y + (i - 1) // n * h
		local gone = card.left == 0
		rect(tx, ty, tileW - 1, h - 1, school(card))
		image(card.art, tx + 1, ty + 1, tileW - 3, h - 3, if gone then 0.12 else 0.55)
		rect(tx + 1, ty + 1, tileW - 3, h - 3, 0x0000006A)
		stackedName(card, tx, ty, tileW, h, 8.4, true, if gone then GREY else WHITE)
		if hover(card, tx, ty, tileW, h, x) then
			rect(tx, ty, tileW - 1, h - 1, 0xFFFFFF30)
		end
	end
	foot(x, y + rows * h, w)
end)

add("A7", "Periodic table", "Each spell is an element: a short code on its school's colour, sorted by cost.", function()
	local n, w = 5, fit(140)
	local tileW = w / n
	local x, y = panel(w)
	local rows = math.ceil(#state.cards / n)
	local h = math.min(28, (BOTTOM - y - BAR) / rows)
	local used = {}
	for i, card in state.cards do
		-- the first two letters, then the first later letter that tells it apart
		local name = string.gsub(string.gsub(card.name, " of ", " "), " the ", " ")
		local later = string.match(name, "^%S+%s+(.*)$") or string.sub(name, 3)
		local start = string.sub(name, 1, 2)
		local code = start .. "?"
		for letter in string.gmatch(later, "%a") do
			if not used[start .. letter] then
				code = start .. letter
				break
			end
		end
		used[code] = true
		local tx, ty = x + (i - 1) % n * tileW, y + (i - 1) // n * h
		local gone = card.left == 0
		local size = math.min(13, h * 0.55)
		rect(tx, ty, tileW - 1, h - 1, if gone then 0x1C1D22D0 else school(card))
		text(card.cost, tx + 2, ty, math.min(7.5, h * 0.4), if gone then GREY else GOLD)
		centred(code, tx, ty + h - size - 2, tileW, size, if gone then GREY else WHITE)
		if hover(card, tx, ty, tileW, h, x) then
			rect(tx, ty, tileW - 1, h - 1, 0xFFFFFF40)
		end
	end
	foot(x, y + rows * h, w)
end)

add("A8", "Names as a paragraph", "Names run on like words, one paragraph per cost, as large as fits.", paragraph)

add("A9", "Ghost text", "Two columns of names with nothing behind them, so the room shows through.", function()
	local cards = filter(state.cards, isLeft)
	local how = slim(190, #cards)
	local w, n = if how then LANE else 190, if how then 1 else 2
	local x, y = dock(w), TOP + 14
	local per = math.max(1, math.ceil(#cards / n))
	local h = math.min(16, (BOTTOM - y - 14) / per)
	local size = math.min(10.5, h * 0.85)
	local top = `Round {state.round}   {record()}   Hand {state.hand}   Deck {state.left}/{state.total}`
	text(top, x, TOP, fitted(top, 9.5, w), WHITE)
	if how == "names" then
		flow("ghost", { { cards = cards } }, x, y, w, BOTTOM, "none", true)
		return
	end
	for i, card in cards do
		local cx, cy = x + (i - 1) // per * w / n, y + (i - 1) % per * h
		local nameSize = fitted(card.name, size, w / n - 14)
		rightAligned(card.cost, cx + 9, cy, size, GOLD)
		text(card.name, cx + 12, cy + (size - nameSize) / 2, nameSize, light(card))
		if hover(card, cx, cy, w / n, h, x) then
			rect(cx, cy, w / n - 1, h, GLOW)
		end
	end
end)

-- B. Group it

add("B1", "Pip curve", "A bar chart of cost, each spell one tile in its bar.", function()
	local w = fit(240)
	local tileW = w / #COSTS
	local x, y = panel(w)
	local groups, tall = byCost(), 1
	for _, group in groups do
		tall = math.max(tall, #group.cards)
	end
	local h = math.min(20, 300 / tall)
	local base = y + tall * h
	rect(x, y, w, tall * h, BODY)
	for column, key in COSTS do
		rect(x + (column - 1) * tileW, base, tileW - 1, 22, NAVY)
		centred(key, x + (column - 1) * tileW, base, tileW, fitted(key, 10, tileW - 1), WHITE)
	end
	for _, group in groups do
		local cx = x + (group.column - 1) * tileW
		centred(copies(group.cards), cx, base + 10.5, tileW, fitted(copies(group.cards), 9, tileW - 1), GOLD)
		for i, card in group.cards do
			tile(card, cx, base - i * h, tileW, h, x, true)
		end
	end
	foot(x, base + 23, w)
end)

add("B2", "Cost by job grid", "Counts only: jobs down the side, costs across the top. Point at a number for its spells.", function()
	local h, w = 18, fit(234)
	local labelW = if w < 180 then 17 else 54 -- only the pictures where it is narrow
	local cellW = (w - labelW) / #COSTS
	local x, y = panel(w)
	rect(x, y, w, 13, TABLE)
	text("Pips", x + 1.5, y + 1, fitted("Pips", 9, labelW - 2), PALE)
	for column, key in COSTS do
		centred(key, x + labelW + (column - 1) * cellW, y + 1, cellW, fitted(key, 9.5, cellW - 0.5), PALE)
	end
	y += 13
	local openers = {}
	for _, group in byRole() do
		rect(x, y, w, h, BODY)
		rect(x, y, labelW, h - 1, group.colour)
		jobIcon(group, x + 1, y + 1.5, 14)
		if labelW > 17 then
			text(group.key, x + 17, y + 4, 9.5, WHITE)
		end
		for column, key in COSTS do
			local cards = filter(group.cards, function(card)
				return costKey(card) == key
			end)
			if #cards > 0 then
				local cx, n = x + labelW + (column - 1) * cellW, copies(cards)
				rect(cx + 0.5, y, cellW - 1, h - 1, group.colour - 0xFF + (if n > 0 then math.min(255, 70 + n * 28) else 24))
				centred(n, cx, y + 3, cellW, fitted(n, 11, cellW - 0.5), if n > 0 then WHITE else GREY)
				table.insert(openers, { key = group.key .. key, x = cx, y = y, w = cellW, h = h, cards = cards, title = `{group.key}, {key} pips` })
			end
		end
		y += h
	end
	foot(x, y, w)
	local open = opened(openers)
	if open then
		rect(open.x, open.y, open.w, open.h - 1, 0xFFFFFF40)
		flyout(open.cards, open.title, x, open.y - 20)
	end
end)

add("B3", "Cost drawers", "A row per cost with its count and odds. Point at one and its spells slide out.", function()
	local w, h = WIDTH, 22
	local x, y = panel(w)
	local groups, most = byCost(), 1
	for _, group in groups do
		most = math.max(most, #group.cards)
	end
	for _, group in groups do
		local n = copies(group.cards)
		group.x, group.y, group.w, group.h = x, y, w, h
		rect(x, y, w, h, BODY)
		rect(x, y, 22, h - 1, BLUE)
		centred(group.key, x, y + 4, 22, 13, WHITE)
		for i, card in group.cards do
			rect(x + 25 + (i - 1) * (w - 66) / most, y + 5, (w - 66) / most - 0.8, h - 11, if card.left > 0 then school(card) else USED)
		end
		centred(n, x + w - 40, y + 5, 16, 11, GOLD)
		centred(odds(n), x + w - 24, y + 5.5, 24, 10, PALE)
		y += h
	end
	foot(x, y, w)
	local open = opened(groups)
	if open then
		rect(x, open.y, w, h - 1, GLOW)
		flyout(open.cards, open.label, x, open.y - 16)
	end
end)

add("B4", "Job lanes", "Pictures grouped by what the spells do, with the odds of drawing one. Point at a heading for names.", function()
	local w, n = fit(150), 7
	local x, y = panel(w)
	local groups, rows = byRole(), 0
	for _, group in groups do
		rows += math.ceil(#group.cards / n)
	end
	local tileW = w / n
	local tileH = math.min(tileW, (BOTTOM - y - BAR - 16 * #groups) / math.max(1, rows))
	for _, group in groups do
		local left = copies(group.cards)
		local h = 15 + math.ceil(#group.cards / n) * tileH
		group.x, group.y, group.w, group.h = x, y, w, 14
		rect(x, y, w, h + 1, BODY)
		rect(x, y, w, 14, group.colour)
		jobIcon(group, x + 2, y + 0.5, 13)
		text(`{group.key}  {left}`, x + 18, y + 1.5, 10.5, WHITE)
		rightAligned(odds(left), x + w - 4, y + 1.5, 10.5, GOLD)
		for i, card in group.cards do
			tile(card, x + (i - 1) % n * tileW, y + 15 + (i - 1) // n * tileH, tileW, tileH, x, true)
		end
		y += h + 1
	end
	foot(x, y, w)
	local open = opened(groups)
	if open then
		flyout(open.cards, open.key, x, open.y - 10)
	end
end)

add("B5", "Repeats first", "Full rows for spells with several copies left. Single copies run together below.", function()
	local w = fit(176)
	local x, y = panel(w)
	local many = filter(state.cards, function(card)
		return card.left > 1
	end)
	local single = filter(state.cards, function(card)
		return card.left == 1
	end)
	local spent = #state.cards - #many - #single
	local h = math.min(20, (BOTTOM - y - BAR - 14) * (if #single > 0 then 0.62 else 1) / math.max(1, #many))
	y = if #many > 0 then columns(many, x, y, w, 1, h, { text = 0.56 }) else y
	if #single > 0 then
		header(`{#single} singles, {round(100 / state.left)}% each`, x, y, w)
		y = flow("singles", { { cards = single } }, x, y + BAR, w, BOTTOM - BAR * 2, "none")
	end
	if spent > 0 then
		header(`{spent} spent`, x, y, w, 8.5, 14, SLATE)
		y += 14
	end
	foot(x, y, w)
end)

add("B6", "Treemap", "The panel is what is left of your deck: each job's band is as tall as its share.", function()
	local w = fit(200)
	local x, y = panel(w)
	local height = BOTTOM - BAR - y
	for _, group in byRole(true) do
		local bandH = height * copies(group.cards) / state.left
		local across, score = 1, math.huge
		for n = 1, 6 do -- the split whose cells come closest to a good shape for a name
			local cellH = bandH / math.ceil(#group.cards / n)
			local off = math.abs(math.log((w - 12) / n / cellH / 1.9))
			if off < score then
				across, score = n, off
			end
		end
		local h = bandH / math.ceil(#group.cards / across)
		rect(x, y, 11, bandH - 1, group.colour)
		if not jobIcon(group, x, y + bandH / 2 - 5.5, 11) then
			centred(string.sub(group.key, 1, 1), x, y + bandH / 2 - 6, 11, 11, WHITE)
		end
		for i, card in group.cards do
			local line = (i - 1) // across
			local cellW = (w - 12) / math.min(across, #group.cards - line * across)
			local cx, cy = x + 12 + (i - 1) % across * cellW, y + line * h
			rect(cx, cy, cellW - 1, h - 1, group.colour)
			image(card.art, cx, cy, cellW - 1, h - 1, 0.35)
			stackedName(card, cx, cy, cellW, h, 9.5, h > 17, WHITE)
			if hover(card, cx, cy, cellW, h, x) then
				rect(cx, cy, cellW - 1, h - 1, 0xFFFFFF30)
			end
		end
		y += bandH
	end
	foot(x, y, w)
end)

add("B7", "Names under jobs", "Every name in view, under headings that say how likely that kind of card is.", function()
	local w = fit(190)
	local x, y = panel(w)
	foot(x, flow("jobs", byRole(), x, y, w, BOTTOM - BAR, "above"), w)
end)

-- Pips I have for this spell: a power pip counts double for my own school.
local function pipsFor(card)
	return state.pips + state.power * (if card.school == state.school then 2 else 1)
end

local function castable(card)
	return pipsFor(card) >= (if card.x then 1 else card.pips) and state.shadow >= card.shadow
end

add("B8", "Opens at your pips", "Costs as rows, with the dearest you can afford already open. Point at another to slide it out.", function()
	local w = WIDTH
	local x, y = panel(w)
	local groups, mine, openers = byCost(), nil, {}
	for _, group in groups do
		if group.key ~= "X" and #filter(group.cards, function(card) return card.left > 0 and castable(card) end) > 0 then
			mine = group
		end
	end
	for _, group in groups do
		local n, here = copies(group.cards), group == mine
		rect(x, y, w, 16, if here then AMBER else BODY)
		rect(x, y, 20, 15, BLUE)
		centred(group.key, x, y + 1.5, 20, 11, WHITE)
		text(if here then `{n} you can cast` else `{n} left`, x + 25, y + 2, 10, if here then WHITE else GOLD)
		rightAligned(odds(n), x + w - 4, y + 2, 10, PALE)
		if not here then
			group.x, group.y, group.w, group.h = x, y, w, 16
			table.insert(openers, group)
		end
		y += 16
		if here then
			local cards = filter(group.cards, isLeft)
			y = columns(cards, x, y, w, 1, math.min(19, 210 / #cards), { noChance = true, text = 0.56, artAlpha = 0.7 })
		end
	end
	foot(x, y, w)
	local open = opened(openers)
	if open then
		rect(x, open.y, w, 15, GLOW)
		flyout(open.cards, open.label, x, open.y - 16)
	end
end)

-- C. Show less

add("C1", "What I can cast", "Rows only for spells you can afford now, dearest first, and a line for each pip still to go.", function()
	local w = WIDTH
	local x, y = panel(w)
	local now, later = {}, {}
	for _, card in state.cards do
		if card.left > 0 then
			table.insert(if castable(card) then now else later, card)
		end
	end
	table.sort(now, function(a, b)
		local costA, costB = a.pips + a.shadow, b.pips + b.shadow
		return if costA ~= costB then costA > costB else a.name < b.name
	end)
	header(`You can cast {copies(now)} ({odds(copies(now))} to draw one)`, x, y, w, 8.5)
	y += BAR
	local shown = table.move(now, 1, math.min(15, fitting(18, 44), #now), 1, {})
	if #shown > 0 then
		y = columns(shown, x, y, w, 1, 18, { text = 0.56, noChance = true, artAlpha = 0.6 })
	end
	if #now > #shown then
		header(`+{#now - #shown} cheaper`, x, y, w, 8.5, 14, SLATE)
		y += 14
	end
	local short = {} -- copies by how many pips are missing
	for _, card in later do
		local missing = math.max(1, card.pips - pipsFor(card))
		short[missing] = (short[missing] or 0) + card.left
	end
	for missing = 1, 14 do
		if short[missing] and y <= BOTTOM - BAR - 14 then
			rect(x, y, w, 14, BODY)
			text(`+{missing} {if missing == 1 then "pip" else "pips"}`, x + 4, y + 1.5, 8.5, PALE)
			text(`{short[missing]} more`, x + 60, y + 1.5, 8.5, PALE)
			y += 14
		end
	end
	foot(x, y, w)
end)

add("C2", "Odds board", "No list: the chance of each kind of card next, in three draws and in five. Point at a line for names.", function()
	local w, h = fit(166), 21
	local x, y = panel(w)
	local labelW = if w < 150 then w - 78 else 63
	local cellW = (w - labelW) / 4
	rect(x, y, w, 13, TABLE)
	for i, title in { "left", "next", "in 3", "in 5" } do
		centred(title, x + labelW + (i - 1) * cellW, y + 1.5, cellW, fitted(title, 8.5, cellW - 1), PALE)
	end
	y += 13
	local groups = byRole()
	for _, group in groups do
		local n = copies(group.cards)
		group.x, group.y, group.w, group.h = x, y, w, h
		rect(x, y, w, h, BODY)
		rect(x, y, labelW, h - 1, group.colour)
		local icon = if labelW < 63 then 11 else 16
		jobIcon(group, x + 1, y + (h - 1 - icon) / 2, icon)
		local size = fitted(group.key, 11, labelW - icon - 3)
		text(group.key, x + icon + 2, y + (h - size) / 2 - 0.5, size, WHITE)
		centred(n, x + labelW, y + 4, cellW, fitted(n, 11, cellW - 1), GOLD)
		for i, draws in { 1, 3, 5 } do
			centred(odds(n, draws), x + labelW + i * cellW, y + 5, cellW, fitted("100%", 11, cellW - 1), WHITE)
		end
		y += h
	end
	foot(x, y, w)
	local open = opened(groups)
	if open then
		rect(x, open.y, w, h - 1, GLOW)
		flyout(open.cards, open.key, x, open.y - 30)
	end
end)

add("C3", "Drawn, not remaining", "Turned round: the cards you have drawn, newest first.", function()
	local w = WIDTH
	local x, y = panel(w)
	header("Drawn so far, newest first", x, y, w, 8.5)
	y += BAR
	local n = #state.drawn
	local seen = fitting(18, 32)
	for i = n, math.max(1, n - seen + 1), -1 do
		local card = table.clone(state.drawn[i])
		card.left = 1 -- drawn, but not to be shown as spent
		row(card, x, y, w, 18, { noChance = true, noCount = true, text = 0.56 })
		y += 18
	end
	if n > seen then
		header(`+{n - seen} earlier`, x, y, w, 8.5)
		y += BAR
	end
	foot(x, y, w)
end)

add("C4", "Watch list", "Only heals, blades and spells of eight pips or more. The rest is one number.", function()
	local w = WIDTH
	local x, y = panel(w)
	local listed, shown = {}, {}
	for _, card in state.cards do
		if #shown < fitting(19, 14) and (card.kind == "Heal" or card.kind == "Charm" or card.x or card.pips + card.shadow >= 8) then
			table.insert(shown, card)
			listed[card] = true
		end
	end
	if #shown > 0 then
		y = columns(shown, x, y, w, 1, 19, { text = 0.53 })
	end
	local rest = filter(state.cards, function(card)
		return not listed[card]
	end)
	header(`{copies(rest)} other cards`, x, y, w, 8.5, 14, SLATE)
	foot(x, y + 14, w)
end)

-- D. Point to see more

add("D1", "Fisheye", "The whole list stays put, and rows near the mouse swell to full size.", function()
	local w = fit(150)
	local x, y = panel(w)
	local cards = filter(state.cards, isLeft)
	local n = #cards
	local height = math.min(BOTTOM - BAR - y, n * 20)
	local inside = over(x, y, w, height)
	local at = if inside then (mouse.y - y) / height * n + 0.5 else memory.at or n / 2
	memory.at = at
	local swell = ease("swell", if inside then 1 else 0) * math.max(0, 19 * n / math.max(1, height) - 1)
	local sizes, total = {}, 0
	for i in cards do
		sizes[i] = 1 + swell * math.exp(-((i - at) / 3) ^ 2)
		total += sizes[i]
	end
	for i, card in cards do
		local h = sizes[i] * height / total
		local big = h > 12
		row(card, x, y, w, h, { text = if big then 0.6 else 0.95, noArt = not big, noChance = not big })
		y += h
	end
	foot(x, y, w)
end)

add("D2", "Slide to scroll", "Full-size rows. Moving the mouse up and down the list scrolls it.", function()
	local w, h = fit(138), 20
	local x, y = panel(w)
	local seen = math.min(fitting(20), #state.cards)
	local height, hidden = seen * h, #state.cards - seen
	if over(x, y, w, height) then
		memory.to = math.clamp((mouse.y - y - 30) / math.max(1, height - 60), 0, 1)
	end
	local first = round(ease("first", round((memory.to or 0) * hidden), 0.3))
	for i = 1, seen do
		row(state.cards[first + i], x, y + (i - 1) * h, w - 6, h)
	end
	rect(x + w - 5, y, 5, height, 0x101116C8)
	rect(x + w - 5, y + height * first / #state.cards, 5, height * seen / #state.cards, GOLD)
	foot(x, y + height, w)
end)

-- Full-size rows around one of the cards, level with the mouse.
local function loupe(at, n, x, w, h, from)
	n = math.min(n, #state.cards)
	local first = math.clamp(at - n // 2, 1, #state.cards - n + 1)
	local y = math.clamp(mouse.y - (at - first + 0.5) * h, 58, FLOOR - 10 - n * h)
	for i = first, first + n - 1 do
		row(state.cards[i], x, y + (i - first) * h, w, h)
	end
	rect(x, y + (at - first) * h, w, h - 1, 0xFFFFFF38)
	frame(x, y, w, n * h)
	hovered = { card = state.cards[at], y = y + (at - first) * h, h = h, from = x - 2 }
end

add("D3", "Map and loupe", "A strip of the whole deck in school colours. Point at it for full-size rows.", function()
	local w = 34
	local x, y = dock(w), TOP
	local height = BOTTOM - y - 42
	local h = height / #state.cards
	rect(x, y, w, height, BODY)
	for i, card in state.cards do
		rect(x, y + (i - 1) * h, w, h - math.min(0.8, h / 4), if card.left > 0 then school(card) else SLATE)
		if i == 1 or state.cards[i - 1].cost ~= card.cost then
			text(card.cost, x + 3, y + (i - 1) * h - 1, 10, WHITE)
		end
	end
	rect(x, y + height, w, 42, NAVY)
	centred(state.left, x, y + height + 3, w, 15, WHITE)
	centred("left", x, y + height + 18, w, 9, PALE)
	centred("R" .. state.round, x, y + height + 29, w, 9, PALE)
	frame(x, y, w, height + 42)
	if over(x, y, w, height) then
		loupe(math.clamp((mouse.y - y) // h + 1, 1, #state.cards), 13, x - 175, 170, 20)
	end
end)

add("D4", "Edge drawer", "A thin tab at the edge. Touch it and the whole deck slides out in three columns.", function()
	local tab, w = 26, 426
	local x = dock(tab)
	local inside = over(x, TOP, tab + EDGE, 200) or memory.open and over(x - w, TOP, w + tab + EDGE, 420)
	memory.open = inside
	local out = ease("out", if inside then 1 else 0, 0.25)
	rect(x, TOP, tab, 200, BODY, 4)
	frame(x, TOP, tab, 200)
	centred(state.left, x, TOP + 6, tab, 15, WHITE)
	centred("left", x, TOP + 21, tab, 8.5, PALE)
	for i, group in byRole() do
		local y = TOP + 14 + i * 24
		rect(x + 3, y, tab - 6, 22, group.colour, 2)
		if not jobIcon(group, x + 7.5, y, 11) then
			centred(string.sub(group.key, 1, 1), x, y - 1, tab, 9, WHITE)
		end
		centred(copies(group.cards), x, y + 9, tab, 11, GOLD)
	end
	centred("R" .. state.round, x, TOP + 185, tab, 9.5, WHITE)
	if out > 0.5 then
		local left = x - 2 - w * out
		header(state.name, left, TOP, w, 9.5)
		header(`Round {state.round}   {record()}`, left, TOP + BAR, w)
		local h = math.min(20, 340 / math.ceil(#state.cards / 3))
		foot(left, columns(state.cards, left, TOP + BAR * 2, w, 3, h, { text = 0.6, from = left }), w)
	elseif out > 0.02 then
		rect(x - 2 - w * out, TOP, w * out, 380, BODY)
	end
end)

-- A whole card, or its art and name while the picture is still being drawn.
local function picture(card, x, y, w, h)
	if card.pictures[1] and image(card.pictures[1], x, y, w, h) then
		return
	end
	rect(x, y, w, h, school(card))
	image(card.icon or card.art, x + 2, y + 14, w - 4, w - 4)
	centred(card.name, x, y + 2, w, fitted(card.name, 9, w - 4), WHITE)
end

add("D5", "Spread the deck", "A small badge. Point at it and your real cards are laid out across the screen.", function()
	local w = WIDTH
	local x, y = panel(w)
	header("Point here to spread the deck", x, y, w, 8.5, BAR, SLATE)
	foot(x, y + BAR, w)
	memory.open = over(x, TOP, w, BAR * 4) or memory.open and over(20, 40, W - 20, 550)
	if not memory.open then
		return
	end
	local across, cardW = 6, 0 -- as large as fits
	for n = 6, 16 do
		local size = math.min(60, (x - 20) / n - 3, ((FLOOR - 60) / math.ceil(#state.cards / n) - 3) * CARD_W / CARD_H)
		if size > cardW then
			across, cardW = n, size
		end
	end
	local cardH = cardW * CARD_H / CARD_W
	local stepX, stepY = cardW + 3, cardH + 3
	local rows = math.ceil(#state.cards / across)
	local left, top = x - across * stepX - 8, math.max(45, FLOOR / 2 - rows * stepY / 2)
	-- on the parchment of the game's own deck page
	if not art("deck", left - 5, top - 5, across * stepX + 8, rows * stepY + 8) then
		rect(left - 5, top - 5, across * stepX + 8, rows * stepY + 8, SHEET)
	end
	frame(left - 5, top - 5, across * stepX + 8, rows * stepY + 8)
	for i, card in state.cards do
		local cx, cy = left + (i - 1) % across * stepX, top + (i - 1) // across * stepY
		picture(card, cx, cy, cardW, cardH)
		if card.left == 0 then
			rect(cx, cy, cardW, cardH, 0x0B0C10C8)
		elseif card.left > 1 then
			rect(cx + cardW - 15, cy + cardH - 13, 15, 13, 0x000000D0)
			text("x" .. card.left, cx + cardW - 13, cy + cardH - 12, 11, GOLD)
		end
		local cards = math.max(1, #card.pictures) * (CARD_W + 4)
		hover(card, cx, cy, stepX, stepY, if cx > cards + 4 then cx else cx + stepX + cards)
	end
end)

add("D6", "Hold Alt", "Odds by job at the side. Hold Alt and every name covers the middle of the screen.", function()
	local w = WIDTH
	local x, y = panel(w)
	y = roleLines(x, y, w)
	header("Hold Alt for the full deck", x, y, w, 8.5, 14, SLATE)
	foot(x, y + 14, w)
	if not (isAltHeld and isAltHeld()) then
		return
	end
	local groups = byCost()
	local sheetW, n = 640, 4
	local per = math.max(8, math.ceil((#state.cards + #groups + n) / n))
	local line = math.min(12.6, 440 / per)
	local size, columnW = line * 0.81, sheetW / n
	local left, top = (W - sheetW) / 2, 90
	rect(left, top, sheetW, per * line + 8, SHEET)
	frame(left, top, sheetW, per * line + 8)
	local at = 0
	for _, group in groups do
		if at % per == per - 1 then
			at += 1 -- no heading alone at the foot of a column
		end
		local cx, cy = left + at // per * columnW, top + 4 + at % per * line
		rect(cx + 4, cy, columnW - 8, line - 1, BLUE)
		text(group.label, cx + 7, cy, size, WHITE)
		at += 1
		for _, card in group.cards do
			cx, cy = left + at // per * columnW + 7, top + 4 + at % per * line
			local nameSize = fitted(card.name, size, columnW - 26)
			local nameW = textWidth(card.name, nameSize)
			text(card.name, cx, cy, nameSize, if card.left > 0 then light(card) else SPENT)
			if card.left == 0 then
				rect(cx, cy + size / 2, nameW, 0.7, STRIKE)
			elseif card.left > 1 then
				text(` x{card.left}`, cx + nameW, cy, size, GOLD)
			end
			hover(card, cx, cy, columnW - 12, line, left)
			at += 1
		end
	end
end)

add("D7", "Beads", "One bead per card, one line per cost. The smallest that still shows every card.", function()
	local h = 11.5
	local groups, most = byCost(), 1
	for _, group in groups do
		local n = 0
		for _, card in group.cards do
			n += card.total
		end
		most = math.max(most, n)
	end
	local w = fit(math.max(96, 20 + most * 9.5))
	local bead = math.min(9.5, (w - 20) / most)
	local x, y = dock(w), TOP + BAR
	header(`Round {state.round}   {record()}`, x, TOP, w)
	for _, group in groups do
		rect(x, y, w, h, BODY)
		centred(group.key, x, y + 0.5, 16, 10, PALE)
		local bx = x + 17
		for _, card in group.cards do
			for copy = 1, card.total do
				local there = copy <= card.left
				if not (SCHOOLS[card.school] and art((if there then "emblem_" else "spent_") .. card.school, bx, y + 1, bead, bead)) then
					rect(bx + 0.5, y + 1.2, bead - 1.5, 9, if there then school(card) else 0x3A3B4088, 3)
				end
				if hover(card, bx, y, bead, h, x) then
					rect(bx, y + 0.5, bead - 0.5, 10.4, 0xFFFFFFB0, 3)
				end
				bx += bead
			end
		end
		y += h
	end
	foot(x, y, w)
	if hovered then
		local card = hovered.card
		local labelW = textWidth(card.name, 11) + 10
		rect(x + w - labelW, y + BAR + 2, labelW, 15, 0x101116E8)
		text(card.name, x + w - labelW + 5, y + BAR + 4, 11, light(card))
	end
end)

add("D8", "Classic and loupe", "The classic panel; pointing at it shows the nearby rows at full size beside it.", function()
	byId.A1.paint()
	local x, y = W - WIDTH - EDGE, TOP + BAR * 2
	local h = math.min(20, (BOTTOM - y - BAR) / #state.cards)
	if h < 15 and over(x, y, WIDTH, h * #state.cards) then
		loupe(math.clamp((mouse.y - y) // h + 1, 1, #state.cards), 11, x - 180, 176, 21)
	end
end)

-- E. Take turns

add("E1", "Pages", "Full-size rows, a page at a time. Point at the list to hold it, or at a page's costs to turn to it.", function()
	local w, h = WIDTH, 20
	local per = fitting(h, 18)
	local x, y = panel(w)
	local n = math.ceil(#state.cards / per)
	local page = os.clock() // 4 % n
	if over(x, TOP, w, BOTTOM - TOP) then
		page = math.min(n - 1, memory.page or page)
	end
	local below = y + math.min(per, #state.cards) * h
	for i = 0, n - 1 do
		if over(x + i * w / n, below, w / n, 18) then
			page = i
		end
	end
	memory.page = page
	for i = 1, per do
		local card = state.cards[page * per + i]
		if card then
			row(card, x, y + (i - 1) * h, w, h)
		end
	end
	if n > 1 then
		for i = 0, n - 1 do
			local last = state.cards[math.min(#state.cards, (i + 1) * per)]
			rect(x + i * w / n, below, w / n - 1, 17, if i == page then AMBER else SLATE)
			local label = `{state.cards[i * per + 1].cost}-{last.cost}`
			centred(label, x + i * w / n, below + 3, w / n, fitted(label, 9.5, w / n - 2), WHITE)
		end
		below += 18
	end
	foot(x, below, w)
end)

add("E2", "Rolling credits", "Full-size rows that keep rolling upwards. Point at the list to stop it.", function()
	local w, h = WIDTH, 20
	local x, y = panel(w)
	local n = #state.cards
	local seen = math.min(fitting(20), n)
	local now = os.clock()
	if n > seen and not over(x, y, w, seen * h) then
		memory.at = (memory.at or 0) + math.min(0.1, now - (memory.last or now)) * 0.9
	end
	memory.last = now
	local first = if n > seen then math.floor(memory.at or 0) else 0
	for i = 0, seen - 1 do -- whole rows at a time, as nothing here can be cut off at the edge
		row(state.cards[(first + i) % n + 1], x, y + i * h, w, h)
	end
	foot(x, y + seen * h, w)
end)

add("E3", "Follows the round", "Two slim columns while you pick a card, a slim strip while the round plays out.", function()
	if state.planning then
		return twoSlimColumns()
	end
	local w = 96
	local x, y = dock(w), TOP + BAR
	header(`Round {state.round}   {record()}`, x, TOP, w)
	for _, group in byRole() do
		rect(x, y, w, 15, BODY)
		rect(x, y, 15, 14, group.colour)
		jobIcon(group, x + 1, y + 0.5, 13)
		text(group.key, x + 18, y + 1.5, 9.5, WHITE)
		rightAligned(copies(group.cards), x + w - 5, y + 1.5, 9.5, GOLD)
		y += 15
	end
	foot(x, y, w)
end)

-- F. Somewhere else

local SHELF = { x = 160, right = 160 } -- the room to its left and right

add("F1", "Bottom shelf", "Art tiles along the bottom, between the game's buttons and the name plates.", function()
	dock(WIDTH)
	dockedBottom = TOP - 4 -- nothing is there but the side deck
	local left, w = SHELF.x, W - SHELF.x - SHELF.right
	local n = #state.cards
	local rows = if n * 24 <= w then 1 else 2
	local across = math.ceil(n / rows)
	local size = math.min(24, w / across)
	local x, y = left + (w - math.min(across, n) * size) / 2, FLOOR - 124 - rows * size
	header(`{state.name}    Round {state.round}   {record()}    Hand {state.hand}    Deck {state.left}/{state.total}    {oneCopy()}`,
		left, y - BAR, w, 9)
	for i, card in state.cards do
		local tx, ty = x + (i - 1) % across * size, y + (i - 1) // across * size
		tile(card, tx, ty, size, size, x)
		if hovered and hovered.card == card then -- its card goes above the shelf, not beside it
			hovered.y, hovered.h = y - BAR - CARD_H - 4, CARD_H
			hovered.from = math.clamp(tx + size / 2 + math.max(1, #card.pictures) * (CARD_W + 4) / 2, 8 + math.max(1, #card.pictures) * (CARD_W + 4), W)
		end
	end
end)

add("F2", "Both sides", "Cheap spells on the left below the enemies' casts, dear ones on the right.", function()
	local w = WIDTH
	local x, y = panel(w)
	local leftTop = state.foesBottom + 6
	-- shared out so that rows are equally tall on both sides
	local leftRoom, rightRoom = math.max(0, LEFT_BOTTOM - leftTop - BAR), BOTTOM - y - BAR
	local n = math.floor(#state.cards * leftRoom / (leftRoom + rightRoom))
	local cheap, dear = table.move(state.cards, 1, n, 1, {}), table.move(state.cards, n + 1, #state.cards, 1, {})
	foot(x, columns(dear, x, y, w, 1, math.min(20, rightRoom / #dear), { text = 0.62 }), w)
	if n > 0 then
		ox = -state.foesAside
		header(`My deck, {cheap[1].cost} to {cheap[n].cost} pips`, EDGE, leftTop, w)
		columns(cheap, EDGE, leftTop + BAR, w, 1, math.min(20, leftRoom / n), { text = 0.62 })
		state.foesBottom = leftTop + BAR + math.min(20, leftRoom / n) * n
	end
end)

add("F3", "Solitaire", "Your real cards, overlapped so that only the titles show.", function()
	local w = fit(300)
	local n = math.max(2, w // 75)
	local cardW = w / n - 3
	local cardH = cardW * 110 / 72
	local x, y = panel(w)
	local per = math.ceil(#state.cards / n)
	local step = math.min(18, (BOTTOM - BAR - y - cardH) / math.max(1, per - 1))
	for i, card in state.cards do
		local cx, cy = x + (i - 1) // per * (cardW + 3), y + (i - 1) % per * step
		picture(card, cx, cy, cardW, cardH)
		if card.left == 0 then
			rect(cx, cy, cardW, cardH, 0x000000B8)
		end
		hover(card, cx, cy, cardW, if i % per == 0 or i == #state.cards then cardH else step, x)
	end
	foot(x, y + (per - 1) * step + cardH, w)
end)

add("F4", "Ask the game's deck", "Only two bars. While you pick a card, point at the game's own \"Cards 57 of 64\" to see what is left.", function()
	local w = WIDTH
	local x, y = panel(w)
	local place = state.counter
	if not place then
		memory.open = false
		header("Point at the game's own deck", x, y, w, 8.5, 14, SLATE)
		return foot(x, y + 14, w)
	end
	foot(x, y, w)
	local left, top, deckW, deckH = place[1] * W, place[2] * 600, place[3] * W, place[4] * 600
	local per = math.max(1, math.ceil(#state.cards / 4))
	local h = math.min(12, (top - 60) / per)
	local sheetTop = top - 2 - per * h
	left = math.min(left, W - 526)
	rect(place[1] * W, top + deckH - 14, deckW, 14, 0x000000C0)
	centred("point to see", place[1] * W, top + deckH - 12, deckW, fitted("point to see", 9, deckW - 4), GOLD)
	memory.open = over(place[1] * W, top - 4, deckW, deckH + 4) or memory.open and over(left - 6, sheetTop - BAR, 532, top - sheetTop + BAR)
	if not memory.open then
		return
	end
	header(`{state.left} left in the deck   {oneCopy()}`, left, sheetTop - BAR, 520, 9.5)
	frame(left, sheetTop - BAR, 520, per * h + BAR)
	for i, card in state.cards do
		local cx, cy = left + (i - 1) // per * 130, sheetTop + (i - 1) % per * h
		local size = h * 0.85
		rect(cx, cy, 130, h, if i % 2 == 0 then BODY else STRIPE)
		rect(cx, cy, 15, h, school(card))
		centred(card.cost, cx, cy + 0.5, 15, fitted(card.cost, size, 14), WHITE)
		text(card.name, cx + 18, cy + 0.5, fitted(card.name, size, 95), if card.left > 0 then WHITE else GREY)
		if card.left > 1 then
			text("x" .. card.left, cx + 115, cy + 0.5, size, GOLD)
		end
		if hover(card, cx, cy, 130, h, left) then
			rect(cx, cy, 130, h, 0xFFFFFF30)
		end
	end
end)

-- G. Combined

add("G1", "Grows with the deck", "Classic up to 20 spells. A wider deck drops spent cards, then becomes two columns.", function()
	if #state.cards <= 20 then
		return byId.A1.paint()
	end
	local cards = filter(state.cards, isLeft)
	local spent = `{#state.cards - #cards} spent`
	if #cards <= 27 then
		local x, y = panel(WIDTH)
		local h = math.min(20, (BOTTOM - y - BAR * 2) / math.max(1, #cards))
		y = if #cards > 0 then columns(cards, x, y, WIDTH, 1, h, { text = math.min(0.62, 10 / h) }) else y
		header(spent, x, y, WIDTH, 8.5, BAR, SLATE)
		return foot(x, y + BAR, WIDTH)
	end
	local h = math.min(17, (BOTTOM - TOP - BAR * 4) / math.ceil(#cards / 2))
	local size = math.min(0.72, 9.5 / h)
	if h * size * s < READABLE or slim(222, #cards) then -- a small window
		return paragraph()
	end
	local w = 222
	local x, y = panel(w)
	header(`{oneCopy()}   {spent}`, x, y, w, 8.5)
	foot(x, columns(cards, x, y + BAR, w, 2, h, { text = size, artAlpha = 0.5, noChance = true, from = x }), w)
end)

-- Every name left, under job headings, in a panel this wide.
local function namesLeft(w)
	local x, y = panel(w)
	local groups = byRole(true)
	if #groups > 0 then
		y = flow("left", groups, x, y, w, BOTTOM - BAR - 14, "above")
	end
	local spent = #state.cards - #filter(state.cards, isLeft)
	header(oneCopy() .. (if spent > 0 then `   {spent} spent` else ""), x, y, w, 8.5, 14, SLATE)
	foot(x, y + 14, w)
end

add("G2", "Job columns", "Rows under job headings with odds, in two columns, or one where your hand needs the room.", function()
	local lines = {}
	for _, group in byRole(true) do
		table.insert(lines, { group = group })
		for _, card in group.cards do
			table.insert(lines, { group = group, card = card })
		end
	end
	local how = slim(222, #lines)
	if how == "names" then
		return namesLeft(LANE)
	end
	local w, n = if how then LANE else 222, if how then 1 else 2
	local x, y = panel(w)
	local per = if n == 1 then #lines else math.max(1, math.ceil((#lines + 2) / 2)) -- room for a heading carried over
	local h = math.min(18, (BOTTOM - y - BAR) / per)
	local size, columnW = math.min(10, h * 0.78), w / n
	local column, at, longest = 0, 0, 0
	local function heading(group, carried)
		local cx, cy = x + column * columnW, y + at * h
		rect(cx, cy, columnW - 1, h - 1, group.colour)
		local n = copies(group.cards)
		local icon = math.min(13, h - 1)
		jobIcon(group, cx + 1, cy + (h - 1 - icon) / 2, icon)
		text(if carried then `{group.key}, more` else `{group.key}  {n}`, cx + icon + 3, cy + (h - size) / 2 - 0.5, size, WHITE)
		if not carried then
			rightAligned(odds(n), cx + columnW - 4, cy + (h - size) / 2 - 0.5, size, GOLD)
		end
		at += 1
	end
	for _, line in lines do
		if n == 2 and column == 0 and (at >= per or not line.card and at >= per - 1) then
			longest, column, at = at, 1, 0
			if line.card then
				heading(line.group, true)
			end
		end
		if line.card then
			row(line.card, x + column * columnW, y + at * h, columnW - 1, h,
				{ text = math.min(0.72, 9.5 / h), artAlpha = 0.5, noChance = true, noCount = line.card.left < 2, from = x })
			at += 1
		else
			heading(line.group)
		end
	end
	foot(x, y + math.max(longest, at) * h, w)
end)

add("G3", "Odds, then a drawer", "Odds by job and your last cards. Point at it and the whole deck comes out beside it.", function()
	local w, drawerW = WIDTH, 420
	local x, y = panel(w)
	y = roleLines(x, y, w)
	header("Last drawn", x, y, w, 8.5, 14, SLATE)
	y += 14
	for i = #state.drawn, math.max(1, #state.drawn - 3), -1 do
		local card = state.drawn[i]
		rect(x, y, w, 16, BODY)
		rect(x, y, 15, 15, school(card))
		centred(card.cost, x, y + 2, 15, fitted(card.cost, 10, 14), WHITE)
		text(card.name, x + 18, y + 2, 10, WHITE, w - 20)
		y += 16
	end
	foot(x, y, w)
	local left = x - drawerW - 3
	memory.open = over(x, TOP, w + EDGE, y + BAR - TOP) or memory.open and over(left, TOP, drawerW + 8, 420)
	if memory.open then
		header(`Full deck   {oneCopy()}`, left, TOP, drawerW, 9.5)
		local h = math.min(19, 380 / math.ceil(#state.cards / 3))
		local bottom = columns(state.cards, left, TOP + BAR, drawerW, 3, h, { text = 0.6, noChance = true, from = left })
		frame(left, TOP, drawerW, bottom - TOP)
	end
end)

add("G4", "Classic, then names", "Classic up to 20 spells. A wider deck becomes names under job headings, in the slimmest readable panel.", function()
	if #state.cards <= 20 then
		return byId.A1.paint()
	end
	local groups = byRole(true)
	local top, bottom = TOP + BAR * 2, BOTTOM - BAR - 14
	local goal = math.max(9.6, 12.2 / s)
	local w = WIDTH
	while w < fit(230) and flowLayout("left", groups, w, bottom - top, "above").size < goal do
		w = math.min(fit(230), w + 14)
	end
	namesLeft(w)
end)

-- Around the designs ----------------------------------------------------------------------------------------

local DEFAULT = "A1"

local function chosen()
	return byId[getDesign and getDesign() or DEFAULT] or byId[DEFAULT]
end

-- The side deck, under whatever the design drew: a tile for each treasure card with the odds that
-- the Draw button brings it next. The design gets less room for it.
local SIDE_LINE = 28

local function sideLines()
	return if (state.sideLeft or 0) == 0 then 0 elseif #state.side <= 7 then 1 else 2
end

local function paintSide()
	local w = math.max(W - EDGE - docked, WIDTH)
	local x, y = W - w - EDGE, dockedBottom + 4
	if W - docked - EDGE < WIDTH - 1 and (hovered or memory.open) then
		return -- a slim design has brought something out where this would go
	end
	local lines, top = sideLines(), y
	y += BAR
	if lines > 0 then
		local across = math.max(7, w // 19, math.ceil(#state.side / lines))
		local cell = w / across
		local size = math.min(cell, SIDE_LINE - 9)
		rect(x, y, w, lines * SIDE_LINE, BODY)
		for i, card in state.side do
			local cx, cy = x + (i - 1) % across * cell, y + (i - 1) // across * SIDE_LINE
			tile(card, cx, cy, cell, size, x)
			if cell >= 14 then
				local chance = card.chance .. "%"
				centred(chance, cx, cy + size - 0.5, cell - 1, fitted(chance, 8, cell - 1), if card.left == 0 then GREY else GOLD)
			end
		end
	end
	local shown = `Side deck {state.sideLeft}/{state.sideTotal}`
	for _, card in state.side do
		if hovered and hovered.card == card then
			shown = `{card.name}  {card.left}/{card.total}  {card.chance}%`
		end
	end
	header(shown, x, top, w)
	frame(x, top, w, BAR + lines * SIDE_LINE)
	docked, dockedBottom = math.min(docked, x), y + lines * SIDE_LINE
end

local lastPainted
local reported = {}
local function paintDeck(design)
	if #state.cards == 0 then -- nothing to lay out
		local x, y = panel(WIDTH)
		return foot(x, y, WIDTH)
	end
	-- A mistake in one design must not take the picker down with it.
	local fine, problem = pcall(design.paint)
	if not fine then
		header(`Design {design.id} failed`, W - WIDTH - EDGE, 44, WIDTH, 9, BAR, 0x8E2F2FFF)
		if report and reported[design.id] ~= problem then
			reported[design.id] = problem
			report(`design {design.id} failed: {problem}`)
		end
	end
end

local function paint(design)
	if design ~= lastPainted then
		lastPainted, memory = design, {}
	end
	if not state.sideTotal then
		return paintDeck(design)
	end
	local bottom = BOTTOM
	BOTTOM -= BAR + 6 + sideLines() * SIDE_LINE
	paintDeck(design)
	BOTTOM = bottom
	paintSide()
end

-- What each opponent has cast, on the left.
local function paintFoes()
	local y, rows = LEFT_TOP, 0
	for _, foe in state.foes do
		rows += #foe.casts
	end
	local h = math.min(20, (LEFT_BOTTOM - y - BAR * #state.foes) / math.max(1, rows))
	for _, foe in state.foes do
		local top = y
		header(foe.name, EDGE, y, WIDTH, 9.5)
		y += BAR
		for _, card in foe.casts do
			row(card, EDGE, y, WIDTH, h, { from = EDGE + 5 + WIDTH + math.max(1, #card.pictures) * (CARD_W + 4) })
			y += h
		end
		frame(EDGE, top, WIDTH, y - top)
	end
	return y
end

-- The design page. It is made of the game's own settings-book art, which the tracker makes ready,
-- and laid out like the game's Realms page, on the 800 by 600 page those are drawn for. Clicks are kept
-- from the game only while the button or this page is on screen.
local MENU = { x = 105, y = 461, w = 569 } -- the menu at the bottom of the settings page, which the tracker finds
-- Our pages, each with a button in the gap above that menu. The row is centred, however many there are.
-- A page that is only for outside a duel is not there during one.
local PAGES = { { id = "design", art = "button", name = "Deck Tracker" }, { id = "import", art = "import", name = "Import Deck", peaceful = true } }
local BUTTONS = { centre = 390, y = 462, size = 44, apart = 50 }
local LIST = { x = 92, y = 247, w = 260, h = 21.5 }
local PASTE, COPY, IMPORT = { 89, 212, 132, 33 }, { 221, 212, 132, 33 }, { 106, 508, 231, 31 }
local PAGER_LEFT, PAGER_RIGHT, OK = { 126, 508, 31, 31 }, { 286, 508, 31, 31 }, { 106, 546, 231, 31 }
local TABS = { 64, 38, 648, 47 } -- the game's own buttons along the top
local INK, CYAN = 0x000000FF, 0x00FFFFFF
local open -- which of our pages is, if any
local page = 1 -- of the designs
local copied = false -- my code is in the clipboard

local groups = {}
for _, design in designs do
	local letter = string.sub(design.id, 1, 1)
	local group = groups[#groups]
	if not group or group.letter ~= letter then
		group = { letter = letter, name = GROUPS[letter], designs = {} }
		table.insert(groups, group)
	end
	table.insert(group.designs, design)
end

local function inside(point, box)
	return point ~= nil and point.x >= box[1] and point.x < box[1] + box[3] and point.y >= box[2] and point.y < box[2] + box[4]
end

-- Text in one of the game's fonts, whose size is the height of a line. Without them, which is so with
-- a tracker started before this page was made, in the overlay's own.
local function letterWidth(value, size, font)
	local scale, w = size / font.height, 0
	for i = 1, #value do
		local letter = font.letters[string.byte(value, i)] or font.letters[63]
		w += letter[1] + letter[2] + letter[3]
	end
	return w * scale
end

local function gameWidth(value, size, name)
	local font = state.fonts[name]
	return if font then letterWidth(value, size, font) else textWidth(value, size * 0.62)
end

local function letters(value, x, y, size, colour, name, font)
	local scale = size / font.height
	local small = if size * s < font.height * 0.7 then "s.png" else ".png"
	for i = 1, #value do
		local code = string.byte(value, i)
		if not font.letters[code] then
			code = 63
		end
		local letter = font.letters[code]
		x += letter[1] * scale
		if code ~= 32 then
			draw.image(`book/{name}/{code}{small}`, (ox + x) * s, (oy + y) * s, letter[2] * scale * s, size * s, colour)
		end
		x += (letter[2] + letter[3]) * scale
	end
end

local function gameText(value, x, y, size, colour, name, outlined)
	local font = state.fonts[name]
	if not font then
		return text(value, x, y + size * 0.19, size * 0.62, if colour == INK then WHITE else colour)
	end
	if outlined then
		for _, offset in { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 } } do
			letters(value, x + offset[1], y + offset[2], size, INK, name, font)
		end
	end
	letters(value, x, y, size, colour, name, font)
end

-- In the middle of a box, and smaller if it is too wide for it.
local function label(value, x, y, w, h, size, colour, name, outlined)
	size = math.min(size, size * w / math.max(1, gameWidth(value, size, name)))
	gameText(value, x + (w - gameWidth(value, size, name)) / 2, y + (h - size) / 2, size, colour, name, outlined)
end

local function paragraphs(value, x, y, w, size, colour)
	local line = ""
	for _, word in string.split(value, " ") do
		local longer = if line == "" then word else `{line} {word}`
		if gameWidth(longer, size, "normal") > w then
			gameText(line, x, y, size, colour, "normal")
			y += size * 0.8
			longer = word
		end
		line = longer
	end
	gameText(line, x, y, size, colour, "normal")
end

local function tip(value, x, bottom)
	local w, h = gameWidth(value, 21, "normal") + 18, 32
	x, bottom = x - w / 2, bottom - h
	for row, side in { "T", "", "B" } do
		local rowH, rowY = if row == 2 then h - 16 else 8, ({ 0, 8, h - 8 })[row]
		art("tip_" .. (if side == "" then "L" else side .. "L"), x, bottom + rowY, 8, rowH)
		art("tip_" .. (if side == "" then "C" else side), x + 8, bottom + rowY, w - 16, rowH)
		art("tip_" .. (if side == "" then "R" else side .. "R"), x + w - 8, bottom + rowY, 8, rowH)
	end
	gameText(value, x + 9, bottom + 5, 21, INK, "normal")
end

local function plate(value, box)
	art((if inside(mouse, box) then "plate_over" else "plate_rest"), box[1], box[2], box[3], box[4])
	label(value, box[1] + 6, box[2], box[3] - 12, box[4], 24.6, YELLOW, "fancy", true)
end

local function arrow(way, box, on)
	art(`arrow_{way}_{if not on then "off" elseif inside(mouse, box) then "over" else "rest"}`, box[1], box[2], box[3], box[4])
end

local function rowBox(i)
	return { LIST.x, LIST.y + (i - 1) * LIST.h, LIST.w, LIST.h }
end

local function pageOf(design)
	for i, group in groups do
		if table.find(group.designs, design) then
			return i
		end
	end
	return 1
end

local function pagesNow()
	return filter(PAGES, function(item)
		return state.idle or not item.peaceful
	end)
end

local function buttonBox(i, count)
	local x = BUTTONS.centre + (i - (count + 1) / 2) * BUTTONS.apart
	return { x - BUTTONS.size / 2, BUTTONS.y, BUTTONS.size, BUTTONS.size }
end

local function canImport()
	return state.pasted ~= nil and state.code ~= nil and not (state.desk and state.desk.state == "busy")
end

local function clickOn(point)
	if inside(point, OK) or inside(point, TABS) then
		open = nil
	elseif open == "import" then
		if inside(point, PASTE) then
			copied = false
			pasteCode()
		elseif inside(point, COPY) and state.code then
			copied = copyText(state.code)
		elseif inside(point, IMPORT) and canImport() then
			copied = false
			importDeck()
		end
		return
	elseif inside(point, PAGER_LEFT) then
		page = math.max(1, page - 1)
	elseif inside(point, PAGER_RIGHT) then
		page = math.min(#groups, page + 1)
	end
	for i, design in groups[page].designs do
		if inside(point, rowBox(i)) then
			setDesign(design.id)
		end
	end
end

-- The right page, with a design as it would look, or the one in use.
local function preview(design)
	local bookX, bookY, bookW, bookMouse = ox, oy, W, mouse
	local counter = state.counter
	ox, oy, W = ox + 2, oy + 50, 704
	mouse = if mouse and mouse.x >= 387 then { x = mouse.x - 2, y = mouse.y - 50 } else nil
	FLOOR, SHELF.x, SHELF.right = 526, 392, 8
	state.counter = nil
	state.foesBottom, state.foesAside = LEFT_TOP + BAR * 2, 0
	paint(design)
	if hovered then
		drawHovered()
	end
	FLOOR, SHELF.x, SHELF.right = 600, 160, 160
	state.counter = counter
	ox, oy, W, mouse = bookX, bookY, bookW, bookMouse
end

local function leftPage(current, pointed)
	art("left", 64, 106, 323, 473)
	label("Your Design", 157, 117, 127, 25, 24.6, INK, "fancy")
	label(current.name, 92, 150, 260, 28, 28, INK, "normal")
	label(groups[page].name, 119, 186, 199, 25, 24.6, INK, "fancy")
	plate("Design", { 89, 212, 200, 33 })
	plate("Code", { 289, 212, 64, 33 })
	for i, design in groups[page].designs do
		local box = rowBox(i)
		if design == current then
			art("mark_down", box[1], box[2], box[3], box[4])
		elseif design == pointed then
			art("mark_over", box[1], box[2], box[3], box[4])
		end
		local colour = if design == current then CYAN else WHITE
		label(design.id, 289, box[2], 60, LIST.h, 23, colour, "normal")
		local size = math.min(23, 23 * 190 / gameWidth(design.name, 23, "normal"))
		gameText(design.name, 98, box[2] + (LIST.h - size) / 2, size, colour, "normal")
	end
	paragraphs((pointed or current).about, 96, 440, 254, 17, 0xE8DCC0FF)
	arrow("left", PAGER_LEFT, page > 1)
	arrow("right", PAGER_RIGHT, page < #groups)
	label(`{page}/{#groups}`, 169, 509, 109, 31, 36.9, INK, "fancy")
	plate("OK", OK)
end

-- The page for importing a deck ------------------------------------------------------------------------

local MOODS = { bad = 0xFF9C80FF, partly = YELLOW, busy = YELLOW, done = 0x9CEB8FFF }
local PARTS = { { id = "main", name = "Deck" }, { id = "side", name = "Side Deck" }, { id = "gear", name = "Item Cards" } }

local function offPlate(value, box)
	art("plate_off", box[1], box[2], box[3], box[4])
	label(value, box[1] + 6, box[2], box[3] - 12, box[4], 24.6, GREY, "fancy", true)
end

local function importLeft()
	art("left", 64, 106, 323, 473)
	label("Your Deck", 157, 117, 127, 25, 24.6, INK, "fancy")
	label(state.mine or "No deck", 92, 150, 260, 28, 28, INK, "normal")
	label("Deck Code", 119, 186, 199, 25, 24.6, INK, "fancy")
	plate("Paste", PASTE)
	if state.code then
		plate("Copy", COPY)
	else
		offPlate("Copy", COPY)
	end

	local code = state.pasted or state.code
	if code then
		gameText(if state.pasted then "The code you pasted:" else "The code of your deck:", 98, 250, 20, CYAN, "normal")
		local size, y, at = 17, 273, 1
		for line = 1, 5 do
			local last = at
			while last < #code and gameWidth(string.sub(code, at, last + 1), size, "normal") < 236 do
				last += 1
			end
			local more = line == 5 and last < #code
			gameText(string.sub(code, at, last) .. (if more then "..." else ""), 98, y, size, WHITE, "normal")
			at, y = last + 1, y + 15
			if at > #code then
				break
			end
		end
	end

	local desk = state.desk or { state = "", text = "" }
	if copied then
		paragraphs("Copied. Paste it wherever you want to share it.", 98, 366, 250, 21, MOODS.done)
	elseif desk.text ~= "" then
		paragraphs(desk.text, 98, 366, 250, 21, MOODS[desk.state] or WHITE)
	elseif state.pasted then
		paragraphs("Ready. The cards are on the right; you do not have the ones in red.", 98, 366, 250, 21, WHITE)
	else
		paragraphs("Copy a deck code, then click Paste or press Ctrl+V.", 98, 366, 250, 21, WHITE)
	end
	paragraphs("Import empties your deck, side deck and item cards, then puts in the cards of the code. Treasure cards go back to your book.",
		96, 440, 254, 17, 0xE8DCC0FF)
	if canImport() then
		plate("Import", IMPORT)
	else
		offPlate("Import", IMPORT)
	end
	plate("OK", OK)
end

-- The cards of the pasted code, or of my deck, in two columns
local function importRight()
	local lines = {}
	for _, part in PARTS do
		local cards = filter(state.slots, function(card)
			return card.part == part.id
		end)
		local all, have = 0, 0
		for _, card in cards do
			all += card.copies
			have += card.have
		end
		if all > 0 then
			table.insert(lines, { heading = `{part.name}  {if have < all then `{have}/{all}` else all}` })
			for _, card in cards do
				table.insert(lines, { card = card })
			end
		end
	end
	label(if state.pasted then "Pasted Deck" else "Your Cards", 400, 112, 296, 26, 28, INK, "fancy")
	if #lines == 0 then
		return label("No cards", 400, 150, 296, 26, 24, INK, "normal")
	end
	local columns = if #lines > 24 then 2 else 1
	local per = math.max(12, math.ceil((#lines + columns - 1) / columns))
	local w, h = 296 / columns, math.min(20, 420 / per)
	local at = 0
	for _, line in lines do
		if line.heading and at % per == per - 1 then
			at += 1 -- not alone at the foot of a column
		end
		local x, y = 400 + at // per * w, 144 + at % per * h
		if line.heading then
			rect(x, y, w - 3, h - 1, NAVY)
			local size = math.min(h * 0.72, 12)
			centred(line.heading, x, y + (h - size) / 2 - 0.5, w - 3, fitted(line.heading, size, w - 12), YELLOW)
		else
			local card = line.card
			local short = card.have < card.copies
			local size = math.min(h * 0.7, 13)
			local textY = y + (h - size) / 2 - 0.5
			local count = if short then `{card.have}/{card.copies}` else `x{card.copies}`
			local countW = textWidth(count, size) + 6
			rect(x, y, w - 3, h - 1, BODY)
			rect(x, y, h * 1.3, h - 1, school(card))
			centred(card.cost, x, textY, h * 1.3, fitted(card.cost, size, h * 1.2), WHITE)
			local nameW = w - 3 - h * 1.3 - 5 - countW
			local nameSize = fitted(card.name, size, nameW)
			text(card.name, x + h * 1.3 + 4, y + (h - nameSize) / 2 - 0.5, nameSize, if short then MOODS.bad else light(card), nameW)
			rightAligned(count, x + w - 6, textY, size, if short then MOODS.bad else GOLD)
			hover(card, x, y, w - 3, h, x)
		end
		at += 1
	end
end

-- Draws the row of settings buttons or a page. Everything here is measured on the game's page.
local function settings(place)
	local frame, frameW, frameMouse = s, W, mouse
	local size = place[3] * W / MENU.w -- of one of the page's pixels
	s *= size
	ox, oy, W = place[1] * frameW / size - MENU.x, place[2] * 600 / size - MENU.y, 800
	if mouse then
		mouse = { x = mouse.x / size - ox, y = mouse.y / size - oy }
	end
	local function keep(box, pass)
		takeClicks((ox + box[1]) * s, (oy + box[2]) * s, box[3] * s, box[4] * s, pass)
	end

	local pages = pagesNow()
	if state.idle ~= true and open == "import" then
		open = nil -- a duel has started
	end
	local x, y = getClick()
	while x do
		local point = { x = x / s - ox, y = y / s - oy }
		if open then
			clickOn(point)
		else
			for i, item in pages do
				if inside(point, buttonBox(i, #pages)) then
					open, page, copied = item.id, pageOf(chosen()), false
				end
			end
		end
		x, y = getClick()
	end

	if open then
		keep(TABS, true) -- they close this page, and work as always
		keep({ 0, 86, 727, 514 })
		art("scroll", 243, 0, 294, 52)
		for _, item in PAGES do
			if item.id == open then
				label(item.name, 290, 0, 200, 26, 28, INK, "fancy")
			end
		end
		if not art("right", 387, 106, 322, 473) then
			rect(64, 106, 645, 473, 0xC8A878FF)
		end
	end
	if open == "import" then
		if isPastePressed() then
			copied = false
			pasteCode()
		end
		importLeft()
		importRight()
		if hovered then
			drawHovered()
		end
	elseif open then
		local current, pointed = chosen(), nil
		for i, design in groups[page].designs do
			if inside(mouse, rowBox(i)) then
				pointed = design
			end
		end
		-- What a design slides out over the left page is on top while the mouse is on the preview.
		if inside(mouse, { 387, 106, 322, 473 }) then
			leftPage(current, pointed)
			preview(current)
		else
			preview(pointed or current)
			leftPage(current, pointed)
		end
	else
		for i, item in pages do
			local box = buttonBox(i, #pages)
			local x, y, w, h = table.unpack(box)
			keep(box)
			local pointed = inside(mouse, box)
			if not art(`{item.art}_{if pointed then "over" else "rest"}`, x, y, w, h) then
				rect(x, y, w, h, NAVY, w / 2)
				centred(if item.id == "import" then "Import" else "Deck", x, y + 16, w, 12, WHITE)
			end
			if pointed then
				tip(item.name, x + w / 2, y - 3)
			end
		end
	end
	s, ox, oy, W, mouse = frame, 0, 0, frameW, frameMouse
end

local cached

-- Pointing at a card spreads the hand over the panels beside it. They slide towards the edge of the window
-- until it closes again. The tracker says where the game's deck is, at the left of the hand.
local STILL = { F1 = true, F4 = true } -- not at the edge, or tied to a place in the game
local aside = { left = 0, right = 0 }

local function stepAside(design)
	local left, right = 0, 0
	if state.counter then
		local reach, top = state.counter[1] * W, state.counter[2] * 600 - 45 -- a card swells upwards too
		if state.foesBottom > top then
			left = EDGE + WIDTH + 3 - reach
		end
		if not STILL[design.id] and dockedBottom > top then
			right = W - reach + 3 - docked
		end
	end
	for side, target in { left = left, right = right } do
		target = if target > 4 then math.min(target, 70) else 0
		local at = aside[side]
		aside[side] = if math.abs(target - at) < 0.5 then target else at + (target - at) * 0.25
	end
end

function OnFrame(width, height)
	local message = getMessage()
	if not message or message == "hide" then
		open = nil
		return
	end
	s, W = height / 600, width / height * 600
	if message ~= cached then
		cached, state = message, parse(message)
		flows = {}
	end
	LANE = math.max(100, W / 2 - HAND - EDGE - 2)
	WIDTH = math.min(132, LANE)
	mouse, hovered = nil, nil
	local x, y = getMouse()
	if x then
		mouse = { x = x / s, y = y / s }
	end

	-- Asked for in every frame, not part of the message, so that the button comes and goes with the page
	local place = { getSettings() }
	if place[1] then -- the settings page is open, and the deck would cover its buttons
		return settings(place)
	end
	open = nil
	if state.idle then
		return
	end
	state.foesAside = aside.left
	ox = -aside.left
	state.foesBottom = paintFoes()
	ox = aside.right
	local design = chosen()
	paint(design)
	ox = 0
	stepAside(design)
	if hovered then
		drawHovered()
	end
end
