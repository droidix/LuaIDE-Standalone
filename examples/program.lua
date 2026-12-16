local counter = require("modules.counter").new(3)
total = 0

local function factorial(n)
    if n <= 1 then return 1 end
    return n * factorial(n - 1)
end

local function calculate(row)
    local nextValue = counter(row.delta)
    local result = factorial(nextValue)
    total = total + result
    return result
end

local row = { name = "first", delta = 1, info = { active = true } }
local result = calculate(row)
print(row.name, result, total)

local sequence = coroutine.create(function()
    local current = counter(1)
    coroutine.yield(current)
    return counter(2)
end)
local ok, first = coroutine.resume(sequence)
assert(ok and first == 5)
local done, last = coroutine.resume(sequence)
assert(done and last == 7)
print("counter", first, last)
