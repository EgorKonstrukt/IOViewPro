-- IOViewPro Lua hardware check for the ESP8266 test firmware.
-- Sandboxed IOViewPro Lua, pure ASCII.

local buf = ""
local pass = 0
local fail = 0

local function has(sub)
  return string.find(buf, sub, 1, true) ~= nil
end

local function count(sub)
  local n = 0
  local pos = 1
  while true do
    local at = string.find(buf, sub, pos, true)
    if not at then
      return n
    end
    n = n + 1
    pos = at + 1
  end
end

local function check(name, ok)
  if ok then
    pass = pass + 1
  else
    fail = fail + 1
  end
  print(string.format("HW_CHECK %s %s", name, ok and "PASS" or "FAIL"))
end

local function send(line)
  ioview.sendText(line .. "\n")
end

ioview.onRx = function(data, dir)
  if dir == "rx" then
    buf = buf .. data
  end
end

local frame0 = string.char(170, 85, 0, 0, 8, 0, 0, 0, 222, 173, 190, 239, 1, 2, 207, 2)
local frame1 = string.char(170, 85, 1, 0, 8, 0, 1, 0, 222, 173, 190, 239, 1, 2, 243, 13)

local hbBase = 0

ioview.after(100, function()
  buf = ""
  send("RESET")
end)

ioview.after(1800, function()
  check("banner", has("IOV8266 READY fw=1.0.0"))
  send("PING")
end)

ioview.after(2600, function()
  check("pong", has("PONG ms="))
  send("ECHO abc123")
end)

ioview.after(3400, function()
  check("echo", has("ECHO abc123"))
  send("INFO")
end)

ioview.after(4200, function()
  check("info_fw", has("INFO fw=1.0.0"))
  check("info_flash", has("flash=4194304"))
  check("info_chip", has("chip=0x"))
  send("LED ON")
end)

ioview.after(5000, function()
  check("led_on", has("LED=1"))
  send("LED OFF")
end)

ioview.after(5800, function()
  check("led_off", has("LED=0"))
  send("BIN 2")
end)

ioview.after(7000, function()
  check("bin_frame_seq0", has(frame0))
  check("bin_frame_seq1", has(frame1))
  check("bin_done", has("BIN DONE n=2"))
  send("RATE 3")
end)

ioview.after(8000, function()
  check("rate_done", has("RATE DONE n=3"))
  check("rate_i2", has("RATE i=2 ms="))
  hbBase = count("HB seq=")
  send("PERIOD 200")
end)

ioview.after(9000, function()
  check("period_200", has("PERIOD 200"))
end)

ioview.after(10000, function()
  check("heartbeat_rate", count("HB seq=") >= hbBase + 3)
  send("PERIOD 1000")
end)

ioview.after(10600, function()
  check("period_1000", has("PERIOD 1000"))
  print(string.format("HW_CHECK SUMMARY pass=%d fail=%d", pass, fail))
  if fail == 0 then
    print("HW_RESULT PASS")
  else
    print("HW_RESULT FAIL")
  end
  ioview.stop()
end)
