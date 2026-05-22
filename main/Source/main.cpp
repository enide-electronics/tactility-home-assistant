#include "HaClient.h"

#include <TactilityCpp/App.h>

extern "C" {

int main(int argc, char* argv[]) {
    registerApp<haclient::HaClient>();
    return 0;
}

}
