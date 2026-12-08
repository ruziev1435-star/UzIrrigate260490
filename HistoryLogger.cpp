// OpenAI ChatGPT assisted with parsing, timestamp handling, and history exchange.
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <system_error>

constexpr char savedAtFormat[] = "%Y-%m-%d %H:%M:%S";
constexpr char tashkentOffset[] = "+05:00";
constexpr int tashkentOffsetSeconds = 5 * 60 * 60;
constexpr auto savedAtClockLength = sizeof("2026-01-01 00:00:00") - 1;
constexpr int maxAgeSeconds = 72 * 60 * 60;
constexpr char historyPath[] = "history.csv";
constexpr char historyHeader[] =
    "startTimeSinceBoot,durationMs,resReading,capReading,savedAt";

struct PumpRecord {
  std::uint32_t startTime;
  std::uint32_t duration;
  int resReading;
  int capReading;
};

void WritePumpRecord(std::ostream& out, const PumpRecord& record) {
  out << record.startTime << ',' << record.duration << ','
      << record.resReading << ',' << record.capReading;
}

std::string FormatStartTime(std::uint32_t startTimeMs) {
  const auto minutes = startTimeMs / 60000;
  const auto seconds = startTimeMs / 1000 % 60;
  const auto milliseconds = startTimeMs % 1000;
  std::ostringstream text;
  text << std::setfill('0') << std::setw(2) << minutes << ':'
       << std::setw(2) << seconds << ':' << std::setw(3) << milliseconds;
  return text.str();
}

std::string FormatSavedAt(std::time_t savedTime, bool useTashkentTime = true) {
  if (savedTime == std::time_t(-1)) {
    return {};
  }
  const std::time_t displayTime = savedTime + (useTashkentTime ? tashkentOffsetSeconds : 0);
  const std::tm* clock = std::gmtime(&displayTime);
  if (clock == nullptr) {
    return {};
  }
  std::ostringstream text;
  text << std::put_time(clock, savedAtFormat);
  return text.str();
}

bool ParseSavedAt(const std::string& savedAt, std::time_t& savedTime) {
  if (savedAt.size() < savedAtClockLength) {
    return false;
  }
  const std::string offset = savedAt.substr(savedAtClockLength);
  // An unlabeled clock time in history.csv is Tashkent time.
  const bool isTashkentTime = offset.empty() || offset == tashkentOffset;
  if (!isTashkentTime && offset != "Z") {
    return false;
  }

  const std::string clockText = savedAt.substr(0, savedAtClockLength);
  std::tm clock{};
  std::istringstream text(clockText);
  if (!(text >> std::get_time(&clock, savedAtFormat))) {
    return false;
  }

  savedTime = timegm(&clock) - (isTashkentTime ? tashkentOffsetSeconds : 0);
  return FormatSavedAt(savedTime, isTashkentTime) == clockText;
}

bool IsRecent(const std::string& savedAt, std::time_t now) {
  std::time_t savedTime;
  if (!ParseSavedAt(savedAt, savedTime)) {
    return false;
  }
  const double ageSeconds = std::difftime(now, savedTime);
  return ageSeconds >= 0 && ageSeconds < maxAgeSeconds;
}

void WriteHistoryRow(std::ostream& out, const PumpRecord& record, const std::string& savedAt) {
  out << FormatStartTime(record.startTime) << ',' << record.duration << ','
      << record.resReading << ',' << record.capReading << ',' << savedAt << '\n';
}

bool SaveHistory(const PumpRecord& record, const std::string& savedAt) {
  std::ofstream file(historyPath, std::ios::app | std::ios::ate);
  if (!file) {
    return false;
  }
  if (file.tellp() == 0) {
    file << historyHeader << '\n';
  }
  WriteHistoryRow(file, record, savedAt);
  file.close();
  return !file.fail();
}

void StripCarriageReturn(std::string& line) {
  if (!line.empty() && line.back() == '\r') {
    line.pop_back();
  }
}

bool ParsePumpRecord(const std::string& line, PumpRecord& record) {
  if (line.find_first_not_of("0123456789,") != std::string::npos) {
    return false;
  }

  std::istringstream row(line);
  char comma1, comma2, comma3;
  if (!(row >> record.startTime >> comma1 >> record.duration >> comma2
            >> record.resReading >> comma3 >> record.capReading)) {
    return false;
  }
  return comma1 == ',' && comma2 == ',' && comma3 == ',' && row.eof() &&
         record.resReading <= 1023 && record.capReading <= 1023;
}

bool ParseStoredRecord(const std::string& fields, PumpRecord& record) {
  const auto firstComma = fields.find(',');
  if (firstComma == std::string::npos) {
    return false;
  }

  // Convert the single readable start time back to milliseconds for the Uno.
  const std::string startText = fields.substr(0, firstComma);
  std::istringstream start(startText);
  std::uint32_t minutes, seconds, milliseconds;
  char colon1, colon2;
  if (!(start >> minutes >> colon1 >> seconds >> colon2 >> milliseconds) ||
      colon1 != ':' || colon2 != ':' || !start.eof() || seconds >= 60 || milliseconds >= 1000) {
    return false;
  }
  const std::uint64_t startMs = std::uint64_t{minutes} * 60000 + seconds * 1000 + milliseconds;
  return startMs <= std::numeric_limits<std::uint32_t>::max() &&
         FormatStartTime(static_cast<std::uint32_t>(startMs)) == startText &&
         ParsePumpRecord(std::to_string(startMs) + fields.substr(firstComma), record);
}

bool PrepareHistory() {
  std::ifstream in(historyPath);
  if (!in.is_open()) {
    std::error_code error;
    return !std::filesystem::exists(historyPath, error) && !error;
  }
  std::string header;
  if (!std::getline(in, header)) {
    return in.eof() && !in.bad();
  }
  StripCarriageReturn(header);
  return header == historyHeader;
}

bool SendHistoryToArduino(std::ostream& serial) {
  std::ifstream in(historyPath);
  const std::time_t now = std::time(nullptr);
  std::string row;
  while (std::getline(in, row)) {
    StripCarriageReturn(row);
    PumpRecord record;
    const auto lastComma = row.rfind(',');
    // Send recent pump runs back to the Uno. Zero-duration readings stay on the Mac.
    if (lastComma == std::string::npos ||
        !ParseStoredRecord(row.substr(0, lastComma), record) ||
        record.duration == 0 ||
        !IsRecent(row.substr(lastComma + 1), now)) {
      continue;
    }
    WritePumpRecord(serial, record);
    serial << '\n' << std::flush;
    if (!serial) {
      return false;
    }
  }

  if (!in.is_open()) {
    std::cerr << "Could not open history.csv.\n";
  } else if (in.bad()) {
    std::cerr << "Could not read all of history.csv.\n";
  }
  serial << "END\n" << std::flush;
  return static_cast<bool>(serial);
}

int main(int argc, char* argv[]) {
  const bool serialMode = argc == 2 && std::string(argv[1]) == "--serial";
  if (!PrepareHistory()) {
    std::cerr << "Could not read history.csv in the current format. Check the header and permissions.\n";
    return 1;
  }
  // In serial mode stdout goes to the Uno and stderr goes to Terminal.
  std::ostream& terminal = serialMode ? std::cerr : std::cout;
  terminal << "Waiting for pump records. Press Control-C to stop.\n" << std::flush;
  bool historyRequested = false;
  std::string line;

  while (std::getline(std::cin, line)) {
    StripCarriageReturn(line);

    if (serialMode && line == "HISTORY") {
      if (!SendHistoryToArduino(std::cout)) {
        std::cerr << "Could not send history over USB.\n";
        return 1;
      }
      continue;
    }

    // Wait for the sketch to speak first, since opening USB can reset the Uno.
    if (serialMode && !historyRequested &&
        (line == "Irrigate" || line == "Inspect" || line == "Wait")) {
      std::cout << "LOAD_HISTORY\n" << std::flush;
      if (!std::cout) {
        std::cerr << "Could not request history over USB.\n";
        return 1;
      }
      historyRequested = true;
    }

    if (serialMode && line.rfind("History ", 0) == 0) {
      terminal << line << '\n' << std::flush;
      continue;
    }

    PumpRecord record;
    if (!ParsePumpRecord(line, record)) {
      continue;
    }

    const std::string savedAt = FormatSavedAt(std::time(nullptr));
    if (savedAt.empty() || !SaveHistory(record, savedAt)) {
      std::cerr << "Could not save history.csv.\n";
      return 1;
    }
    terminal << "Saved " << line << " at " << savedAt
             << " (start " << FormatStartTime(record.startTime) << " since boot)\n" << std::flush;
  }

  if (std::cin.bad()) {
    std::cerr << "Lost the serial connection.\n";
    return 1;
  }
}
