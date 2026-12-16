local function new(start)
    local value = start
    return function(delta)
        value = value + delta
        return value
    end
end

return { new = new }
