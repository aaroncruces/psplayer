#include <pspkernel.h>

#include "lib/psplayer_app.h"

PSP_MODULE_INFO("psplayer", 0, 1, 0);

int main() { //In C++ `auto main() -> int` is also valid.
	return psplayer_app_run();
}
