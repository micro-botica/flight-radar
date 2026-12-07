#include "weather_screen.h"

#include <string.h>

#include "icons.h"
#include "theme.h"

namespace {

lv_obj_t* titleLabel = nullptr;
lv_obj_t* bigIcon = nullptr;
lv_obj_t* temperatureLabel = nullptr;
lv_obj_t* descriptionLabel = nullptr;
lv_obj_t* windLabel = nullptr;
lv_obj_t* chanceLabel = nullptr;
lv_obj_t* card = nullptr;

struct HourColumn {
  lv_obj_t* time;
  lv_obj_t* icon;
  lv_obj_t* temperature;
  lv_obj_t* chance;
};
HourColumn columns[kWeatherForecastHours] = {};

// Sets the label text only when it changed, so LVGL redraws nothing otherwise.
void setText(lv_obj_t* label, const char* text) {
  if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

lv_obj_t* createLabel(lv_obj_t* parent, const lv_font_t* font, uint32_t rgb) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, theme::color(rgb), 0);
  lv_label_set_text(label, "");
  return label;
}

// Transparent container that lays out its children from top to bottom.
lv_obj_t* createColumn(lv_obj_t* parent, lv_coord_t width) {
  lv_obj_t* col = lv_obj_create(parent);
  lv_obj_remove_style_all(col);
  lv_obj_set_size(col, width, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(col, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
  return col;
}

// "Wind" or "Neerslag": a small label in muted color above its value.
lv_obj_t* createStat(lv_obj_t* screen, lv_coord_t offsetX, const char* name) {
  lv_obj_t* col = createColumn(screen, theme::kWeatherStatWidth);
  lv_obj_set_style_pad_row(col, theme::kWeatherStatGap, 0);
  lv_obj_align(col, LV_ALIGN_CENTER, offsetX, theme::kWeatherStatY);
  lv_obj_t* label = createLabel(col, theme::kFontSmall, theme::kMuted);
  lv_label_set_text(label, name);
  return createLabel(col, theme::kFontValue, theme::kTextWhite);
}

void createCard(lv_obj_t* screen) {
  card = lv_obj_create(screen);
  lv_obj_remove_style_all(card);
  lv_obj_set_size(card, theme::kWeatherCardWidth, theme::kWeatherCardHeight);
  lv_obj_align(card, LV_ALIGN_CENTER, 0, theme::kWeatherCardY);
  lv_obj_set_style_radius(card, theme::kPanelRadius, 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(card, theme::color(theme::kSurface), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

  for (int i = 0; i < kWeatherForecastHours; i++) {
    lv_obj_t* col = createColumn(card, theme::kWeatherHourWidth);
    lv_obj_set_style_pad_row(col, theme::kWeatherHourGap, 0);
    columns[i].time = createLabel(col, theme::kFontSmall, theme::kMuted);
    columns[i].icon = iconWeatherCreate(col, theme::kWeatherHourIconSize, WeatherIcon::Cloudy);
    columns[i].temperature = createLabel(col, theme::kFontValue, theme::kTextWhite);
    columns[i].chance = createLabel(col, theme::kFontCallsign, theme::kAccent);
  }
}

}  // namespace

void weatherScreenCreate(lv_obj_t* screen) {
  titleLabel = createLabel(screen, theme::kFontCallsign, theme::kMuted);
  lv_obj_align(titleLabel, LV_ALIGN_CENTER, 0, theme::kWeatherTitleY);

  // Icon and temperature sit side by side in a row that is centered as a
  // whole, so the pair stays in the middle whether it reads "9°" or "-12°".
  lv_obj_t* main = lv_obj_create(screen);
  lv_obj_remove_style_all(main);
  lv_obj_set_size(main, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(main, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(main, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(main, theme::kWeatherMainGap, 0);
  lv_obj_clear_flag(main, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(main, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(main, LV_ALIGN_CENTER, 0, theme::kWeatherMainY);

  bigIcon = iconWeatherCreate(main, theme::kWeatherIconSize, WeatherIcon::Cloudy);
  temperatureLabel = createLabel(main, theme::kFontTemperature, theme::kTextWhite);

  descriptionLabel = createLabel(screen, theme::kFontValue, theme::kText2);
  lv_obj_align(descriptionLabel, LV_ALIGN_CENTER, 0, theme::kWeatherDescriptionY);

  windLabel = createStat(screen, -theme::kWeatherStatX, "Wind");
  chanceLabel = createStat(screen, theme::kWeatherStatX, "Neerslag");

  createCard(screen);

  weatherScreenUpdate(WeatherScreenData());
}

void weatherScreenUpdate(const WeatherScreenData& data) {
  if (titleLabel == nullptr) return;
  const Weather& w = data.weather;
  char text[32];

  setText(titleLabel, data.profileName != nullptr ? data.profileName : "");

  weatherlogic::formatTemperature(w.temperatureC, w.valid, text, sizeof(text));
  setText(temperatureLabel, text);
  lv_obj_set_style_text_color(
      temperatureLabel, theme::color(w.valid ? theme::kTextWhite : theme::kMuted), 0);
  iconWeatherSet(bigIcon, weather::iconFor(w.weatherCode));
  if (!w.valid) iconWeatherSet(bigIcon, WeatherIcon::Cloudy);

  setText(descriptionLabel, weatherlogic::description(w));
  lv_obj_set_style_text_color(descriptionLabel,
                              theme::color(w.valid ? theme::kText2 : theme::kMuted), 0);

  weatherlogic::formatWind(w, text, sizeof(text));
  setText(windLabel, text);
  weatherlogic::formatChance(w.valid ? w.precipitationChance : -1, text, sizeof(text));
  setText(chanceLabel, text);

  // The forecast card has nothing to show before the first fetch.
  if (!w.valid) {
    lv_obj_add_flag(card, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_clear_flag(card, LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < kWeatherForecastHours; i++) {
    const WeatherHour& h = w.hours[i];
    weatherlogic::formatHour(h.hour, text, sizeof(text));
    setText(columns[i].time, text);
    iconWeatherSet(columns[i].icon, weather::iconFor(h.weatherCode));
    weatherlogic::formatTemperature(h.temperatureC, true, text, sizeof(text));
    setText(columns[i].temperature, text);
    weatherlogic::formatChance(h.precipitationChance, text, sizeof(text));
    setText(columns[i].chance, text);
  }
}
