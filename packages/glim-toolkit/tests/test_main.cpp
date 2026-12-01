#include <iostream>

void test_basics();
void test_layout();
void test_scroll();
void test_motion();
void test_pump();
void test_chrome();
void test_state();
void test_text();
void test_text_geometry();
void test_tags();
void test_tilt();
void test_slider();
void test_adjustable();
void test_scoped();
void test_theme();
void test_hit();
void test_focus_moves();
void test_focus_at();
void test_hover();
void test_text_edit();
void test_text_commands();
void test_text_field();
void test_text_actions();
void test_edit_menu();
void test_keys();

int main() {
  test_basics();
  test_layout();
  test_scroll();
  test_motion();
  test_pump();
  test_chrome();
  test_state();
  test_text();
  test_text_geometry();
  test_tags();
  test_tilt();
  test_slider();
  test_adjustable();
  test_scoped();
  test_theme();
  test_hit();
  test_focus_moves();
  test_focus_at();
  test_hover();
  test_text_edit();
  test_text_commands();
  test_text_field();
  test_text_actions();
  test_edit_menu();
  test_keys();

  std::cout << "toolkit tests ok\n";
  return 0;
}
