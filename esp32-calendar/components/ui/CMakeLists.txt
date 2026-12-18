idf_component_register(SRCS screens/ui_Screen1.c
    screens/ui_Screen2.c
    screens/ui_Screen3.c
    screens/ui_Screen4.c
    screens/ui_Screen5.c
    screens/ui_Screen6.c
    screens/ui_Screen7.c
    screens/ui_Screen8.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    INCLUDE_DIRS "." "screens" "components"
    REQUIRES lvgl__lvgl)
