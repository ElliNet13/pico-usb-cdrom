static int speed;
static void sleep_ms(unsigned ms) { (void)ms; }
#define spi1 1
#define CLK_SLOW_DEFAULT 100000
typedef struct {
  int spi_inst, clk_slow, clk_fast, pin_miso, pin_cs, pin_sck, pin_mosi, pullup;
} pico_fatfs_spi_config_t;
static bool pico_fatfs_set_spi_config(const pico_fatfs_spi_config_t *cfg) {
  speed = cfg->clk_fast;
  return cfg->spi_inst == spi1 && cfg->pin_miso == 8 && cfg->pin_cs == 9 &&
         cfg->pin_sck == 10 && cfg->pin_mosi == 11;
}
