#include "内存数据仓库.h"
#include "网页服务器初版.h"

int main() {
    addSampleRecords();
    startHttpServer(8000);
    return 0;
}
