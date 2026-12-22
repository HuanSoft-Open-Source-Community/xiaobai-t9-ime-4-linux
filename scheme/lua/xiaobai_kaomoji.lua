-- 小白T9 · 颜文字候选（7 前缀模式，默认关闭）
-- 开关：在 xiaobai_simp.custom.yaml 的 patch 里写 `xiaobai/kaomoji: true` 才启用；未设置或 false 时不出颜文字。
-- 词库：用户目录 `dicts/ywz.dict.yaml`（上游 ywz 颜文字词库，编码形如 7shengqi，不并入主词库）。
-- 用法：先按 7，再按分类拼音的九键编码；例如 71496414（7+shengqi）→ 生气类颜文字。
-- 只有 7 开头且长度足够的输入才参与；7 单独（字母）与 7+短码（标点）保持原样。
local M = {}

local cat_names = {
  gaoxing = "开心",
  qita = "其他",
  nanshou = "难受",
  jingya = "惊讶",
  shengqi = "生气",
  xihuan = "喜欢",
  wuyv = "无语",
  haixiu = "害羞",
}

-- 与方案 speller/algebra 的字母→九键映射保持一致。
local letter_digit = {
  a = "8", b = "8", c = "8",
  d = "9", e = "9", f = "9",
  g = "4", h = "4", i = "4",
  j = "5", k = "5", l = "5",
  m = "6", n = "6", o = "6",
  p = "1", q = "1", r = "1", s = "1",
  t = "2", u = "2", v = "2",
  w = "3", x = "3", y = "3", z = "3",
}

local by_code    -- { ["71496414"] = { {text=..., name=...}, ... } }
local codes      -- 前缀匹配用，按码长排序
local loaded = false

local function digit_code(pinyin)
  local out = { "7" }
  for ch in pinyin:gmatch("%a") do
    local d = letter_digit[ch]
    if not d then return nil end
    out[#out + 1] = d
  end
  return table.concat(out)
end

local function load()
  if loaded then return end
  loaded = true
  by_code = {}
  codes = {}
  local path = rime_api.get_user_data_dir() .. "/dicts/ywz.dict.yaml"
  local f = io.open(path, "r")
  if not f then return end
  local started = false
  for line in f:lines() do
    if not started then
      if line:match("^%.%.%.%s*$") then started = true end
    else
      local text, code = line:match("^([^\t]+)\t([^\t]+)")
      if text and code then
        local pinyin = code:match("^7(%a+)$")
        if pinyin then
          local d = digit_code(pinyin)
          if d then
            local bucket = by_code[d]
            if not bucket then
              bucket = {}
              by_code[d] = bucket
              codes[#codes + 1] = d
            end
            bucket[#bucket + 1] = { text = text, name = cat_names[pinyin] or pinyin }
          end
        end
      end
    end
  end
  f:close()
  table.sort(codes, function(a, b) return #a < #b end)
end

function M.func(input, seg, env)
  if not input or input:sub(1, 1) ~= "7" then return end
  if env.engine.schema.config:get_bool("xiaobai/kaomoji") ~= true then return end
  if #input < 4 then return end
  load()
  local exact = by_code and by_code[input]
  if exact then
    for _, item in ipairs(exact) do
      local c = Candidate("kaomoji", seg.start, seg._end, item.text, item.name)
      c.quality = 100
      yield(c)
    end
    return
  end
  local shown = 0
  for _, d in ipairs(codes) do
    if shown >= 8 then break end
    if d:sub(1, #input) == input then
      for _, item in ipairs(by_code[d]) do
        if shown >= 8 then break end
        local c = Candidate("kaomoji", seg.start, seg._end, item.text, item.name)
        c.quality = 90 - shown
        yield(c)
        shown = shown + 1
      end
    end
  end
end

return M
