local cycle = {}
cycle.self = cycle
setmetatable(cycle, cycle)
local deep = {}
local node = deep
for i = 1, 1000 do
    node.child = {}
    node = node.child
end
local wide = {}
for i = 1, 2000 do wide[i] = i end
local large = string.rep("x", 150000)
local tagged = setmetatable({}, { __index = function() error("throwing watch") end })
local big = 9007199254740993
local change = 3
print(change, big, #large, wide[2000])
