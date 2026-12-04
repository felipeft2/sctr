#ifndef SCTR_UI_H
#define SCTR_UI_H

#include "microui.h"
#include "system_context.h"

// Builds one frame of the status interface. Call between mu_begin/mu_end.
void sctr_ui(mu_Context* ui, systemContext* ctx);

#endif
