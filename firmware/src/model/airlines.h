#pragma once

// Airline names from the callsign (issue #20). An airline flight uses the
// three letter ICAO code of its airline followed by the flight number, for
// example "KLM1683" or "EZY45TR". The data source has no airline name, so a
// small built-in table covers the airlines that are common over the
// Netherlands and Europe. Unknown codes give no name: the detail card then
// leaves the line empty. Pure logic, tested on a PC.

#include <string.h>

struct AirlineCode {
  char code[4];
  const char* name;
};

// Sorted by code, so a reader can find a line quickly. Kept in flash.
constexpr AirlineCode kAirlines[] = {
    {"AAL", "American Airlines"},
    {"ACA", "Air Canada"},
    {"AEA", "Air Europa"},
    {"AEE", "Aegean Airlines"},
    {"AFR", "Air France"},
    {"AIC", "Air India"},
    {"AUA", "Austrian Airlines"},
    {"BAW", "British Airways"},
    {"BCS", "DHL"},
    {"BEL", "Brussels Airlines"},
    {"BOX", "AeroLogic"},
    {"BTI", "airBaltic"},
    {"CAL", "China Airlines"},
    {"CCA", "Air China"},
    {"CFG", "Condor"},
    {"CLX", "Cargolux"},
    {"CND", "Corendon Dutch Airlines"},
    {"CPA", "Cathay Pacific"},
    {"CSN", "China Southern"},
    {"CXI", "Corendon Airlines"},
    {"DAL", "Delta Air Lines"},
    {"DHK", "DHL Air UK"},
    {"DLH", "Lufthansa"},
    {"EIN", "Aer Lingus"},
    {"EJU", "easyJet Europe"},
    {"ELY", "El Al"},
    {"ENT", "Enter Air"},
    {"ETD", "Etihad Airways"},
    {"EVA", "EVA Air"},
    {"EWG", "Eurowings"},
    {"EXS", "Jet2"},
    {"EZS", "easyJet Switzerland"},
    {"EZY", "easyJet"},
    {"FDX", "FedEx"},
    {"FIN", "Finnair"},
    {"GEC", "Lufthansa Cargo"},
    {"IBE", "Iberia"},
    {"ICE", "Icelandair"},
    {"ITY", "ITA Airways"},
    {"JAF", "TUI fly Belgium"},
    {"JAL", "Japan Airlines"},
    {"KAL", "Korean Air"},
    {"KLC", "KLM Cityhopper"},
    {"KLM", "KLM Royal Dutch Airlines"},
    {"KQA", "Kenya Airways"},
    {"LGL", "Luxair"},
    {"LOG", "Loganair"},
    {"LOT", "LOT Polish Airlines"},
    {"MAU", "Air Mauritius"},
    {"MPH", "Martinair"},
    {"MSR", "EgyptAir"},
    {"NOZ", "Norwegian"},
    {"NSZ", "Norwegian"},
    {"PGT", "Pegasus Airlines"},
    {"QTR", "Qatar Airways"},
    {"RAM", "Royal Air Maroc"},
    {"RUK", "Ryanair UK"},
    {"RYR", "Ryanair"},
    {"SAS", "SAS Scandinavian Airlines"},
    {"SIA", "Singapore Airlines"},
    {"SVA", "Saudia"},
    {"SWR", "Swiss"},
    {"SXS", "SunExpress"},
    {"TAP", "TAP Air Portugal"},
    {"TFL", "TUI fly"},
    {"THY", "Turkish Airlines"},
    {"TOM", "TUI Airways"},
    {"TRA", "Transavia"},
    {"TVF", "Transavia France"},
    {"TVS", "Smartwings"},
    {"UAE", "Emirates"},
    {"UAL", "United Airlines"},
    {"UPS", "UPS Airlines"},
    {"VIR", "Virgin Atlantic"},
    {"VLG", "Vueling"},
    {"WMT", "Wizz Air Malta"},
    {"WUK", "Wizz Air UK"},
    {"WZZ", "Wizz Air"},
};

constexpr int kAirlineCount = sizeof(kAirlines) / sizeof(kAirlines[0]);

// Name of the airline that flies `callsign`, or nullptr when unknown. Only
// callsigns of three letters followed by a digit count as airline flights;
// others (a registration such as "PHABC", or ground vehicles) give nullptr.
inline const char* airlineName(const char* callsign) {
  if (callsign == nullptr) return nullptr;
  for (int i = 0; i < 3; i++) {
    if (callsign[i] < 'A' || callsign[i] > 'Z') return nullptr;
  }
  if (callsign[3] < '0' || callsign[3] > '9') return nullptr;
  for (int i = 0; i < kAirlineCount; i++) {
    if (strncmp(callsign, kAirlines[i].code, 3) == 0) return kAirlines[i].name;
  }
  return nullptr;
}
