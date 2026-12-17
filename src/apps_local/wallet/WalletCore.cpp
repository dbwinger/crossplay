#include "WalletCore.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace wallet {
namespace {

constexpr char kHeader[] = "WALLET ";

struct Field {
  const char* key;
  bool wide;  // int64_t rather than int32_t
  size_t offset;
};

#define WALLET_FIELD(name, wide) {#name, wide, offsetof(Wallet, name)}
constexpr Field kFields[] = {
    WALLET_FIELD(balance, true),       WALLET_FIELD(earned, true),        WALLET_FIELD(todayDay, false),
    WALLET_FIELD(earnedToday, false),  WALLET_FIELD(flip, false),         WALLET_FIELD(choice, false),
    WALLET_FIELD(truefalse, false),    WALLET_FIELD(written, false),      WALLET_FIELD(answered, false),
    WALLET_FIELD(studyDays, false),    WALLET_FIELD(lastStudyDay, false), WALLET_FIELD(streakDays, false),
    WALLET_FIELD(bestStreakDays, false),
    WALLET_FIELD(calDaily, false),     WALLET_FIELD(calOneOff, false),    WALLET_FIELD(calBonus, false),
};
#undef WALLET_FIELD

const Field* findField(const char* key, size_t keyLen) {
  for (const Field& f : kFields) {
    if (std::strlen(f.key) == keyLen && std::memcmp(f.key, key, keyLen) == 0) return &f;
  }
  return nullptr;
}

bool parseNumber(const char* p, const char* end, int64_t& out) {
  char tmp[24];
  const size_t n = static_cast<size_t>(end - p);
  if (n == 0 || n >= sizeof(tmp)) return false;
  std::memcpy(tmp, p, n);
  tmp[n] = '\0';
  char* stop = nullptr;
  out = std::strtoll(tmp, &stop, 10);
  return stop == tmp + n;
}

void setField(Wallet& w, const Field& f, const int64_t value) {
  char* base = reinterpret_cast<char*>(&w) + f.offset;
  if (f.wide) {
    std::memcpy(base, &value, sizeof(int64_t));
  } else {
    const int32_t narrow = static_cast<int32_t>(value);
    std::memcpy(base, &narrow, sizeof(int32_t));
  }
}

int64_t getField(const Wallet& w, const Field& f) {
  const char* base = reinterpret_cast<const char*>(&w) + f.offset;
  if (f.wide) {
    int64_t v;
    std::memcpy(&v, base, sizeof(v));
    return v;
  }
  int32_t v;
  std::memcpy(&v, base, sizeof(v));
  return v;
}

void keepUnknown(Wallet& w, const char* line, const size_t len) {
  const size_t used = std::strlen(w.extra);
  if (used + len + 2 > kExtraBytes) return;
  std::memcpy(w.extra + used, line, len);
  w.extra[used + len] = '\n';
  w.extra[used + len + 1] = '\0';
}

void noteStudyDay(Wallet& w, const int32_t today) {
  if (today < 0 || today <= w.lastStudyDay) return;
  w.streakDays = (w.lastStudyDay >= 0 && today == w.lastStudyDay + 1) ? w.streakDays + 1 : 1;
  w.lastStudyDay = today;
  ++w.studyDays;
  if (w.streakDays > w.bestStreakDays) w.bestStreakDays = w.streakDays;
}

void credit(Wallet& w, const int32_t amount, const int32_t today) {
  w.balance += amount;
  w.earned += amount;
  if (today >= 0) {
    if (w.todayDay != today) {
      w.todayDay = today;
      w.earnedToday = 0;
    }
    w.earnedToday += amount;
  }
}

void pay(Wallet& w, const Answer a, const int32_t today) {
  credit(w, kPay[static_cast<int>(a)], today);
  switch (a) {
    case Answer::Flip:
      ++w.flip;
      break;
    case Answer::Choice:
      ++w.choice;
      break;
    case Answer::TrueFalse:
      ++w.truefalse;
      break;
    case Answer::Written:
      ++w.written;
      break;
  }
  noteStudyDay(w, today);
}

}  // namespace

Read parse(const char* text, const size_t len, Wallet& out) {
  out = Wallet{};
  const char* p = text;
  const char* end = text + len;
  const char* nl = static_cast<const char*>(std::memchr(p, '\n', len));
  const size_t headerLen = sizeof(kHeader) - 1;
  if (nl == nullptr || static_cast<size_t>(nl - p) <= headerLen || std::memcmp(p, kHeader, headerLen) != 0) {
    return Read::NotAWallet;
  }
  int64_t version = 0;
  if (!parseNumber(p + headerLen, nl, version) || version < 1) return Read::NotAWallet;
  out.version = static_cast<int>(version);
  if (text[len - 1] != '\n') return Read::Damaged;
  p = nl + 1;

  bool sawBalance = false;
  while (p < end) {
    nl = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(end - p)));
    const char* space = static_cast<const char*>(std::memchr(p, ' ', static_cast<size_t>(nl - p)));
    const Field* field = space ? findField(p, static_cast<size_t>(space - p)) : nullptr;
    int64_t value = 0;
    if (field != nullptr) {
      if (!parseNumber(space + 1, nl, value)) return Read::Damaged;
      setField(out, *field, value);
      sawBalance = sawBalance || std::strcmp(field->key, "balance") == 0;
    } else if (nl > p) {
      keepUnknown(out, p, static_cast<size_t>(nl - p));
    }
    p = nl + 1;
  }
  return sawBalance ? Read::Ok : Read::Damaged;
}

size_t write(const Wallet& w, char* buf, const size_t cap) {
  size_t used = 0;
  const auto put = [&](const char* fmt, auto... args) {
    if (used >= cap) return false;
    const int n = std::snprintf(buf + used, cap - used, fmt, args...);
    if (n < 0 || static_cast<size_t>(n) >= cap - used) {
      used = cap;
      return false;
    }
    used += static_cast<size_t>(n);
    return true;
  };
  bool ok = put("WALLET %d\n", w.version);
  for (const Field& f : kFields) ok = ok && put("%s %" PRId64 "\n", f.key, getField(w, f));
  ok = ok && put("%s", w.extra);
  return ok ? used : 0;
}

bool writable(const Wallet& w) { return w.version <= kVersion; }

int32_t dayNumber(const int year, const int month, const int day) {
  const int y = month <= 2 ? year - 1 : year;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = y - era * 400;
  const int mp = (month + 9) % 12;
  const int doy = (153 * mp + 2) / 5 + day - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

void recordAnswer(Wallet& w, const Answer a, const bool correct, const int32_t today) {
  ++w.answered;
  if (correct) pay(w, a, today);
}

void recordOverride(Wallet& w, const int32_t today) { pay(w, Answer::Written, today); }

void recordCalendar(Wallet& w, const CalendarPay kind, const int32_t today) {
  switch (kind) {
    case CalendarPay::Daily:
      credit(w, kDailyTaskPay, today);
      ++w.calDaily;
      break;
    case CalendarPay::OneOff:
      credit(w, kOneOffTaskPay, today);
      ++w.calOneOff;
      break;
    case CalendarPay::Bonus:
      credit(w, kDailyBonus, today);
      ++w.calBonus;
      break;
  }
}

bool spend(Wallet& w, const int64_t amount) {
  if (amount < 0 || amount > w.balance) return false;
  w.balance -= amount;
  return true;
}

int64_t earnedOn(const Wallet& w, const int32_t today) { return w.todayDay == today ? w.earnedToday : 0; }

int32_t streakAsOf(const Wallet& w, const int32_t today) {
  if (w.lastStudyDay < 0 || today > w.lastStudyDay + 1) return 0;
  return w.streakDays;
}

}  // namespace wallet
