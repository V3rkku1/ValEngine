// A whole drill in a line of text, to send to a friend in any chat: nothing else is needed on either side.
#pragma once
#include "game/drills/drill_plan.h"
#include <string>

std::string writeDrillCode(const DrillPlan& plan);
// The first code in the text, whatever is around it. False: plan stays as it was and error says why.
bool readDrillCode(const std::string& text, DrillPlan& plan, std::string& error);
