APP := App/apps/kisstnc
OUT := build/Apps/KISSTNC.app

.PHONY: all cwfm test test-link test-bt test-bt-mock bt-baud bt-info bt-profile bt-roles telink-reference test-telink clean
all:
	cd $(APP) && bash build.sh
	cd $(APP) && python3 test/check_app.py
	mkdir -p $(dir $(OUT))
	cp $(APP)/KISSTNC.app $(OUT)

cwfm:
	cd App/apps/cwfm && bash build.sh
	cd App/apps/cwfmedit && bash build.sh
	python3 -B App/apps/cwfm/test/test_cwfm.py
	mkdir -p build/Apps
	cp App/apps/cwfm/CWFM.app App/apps/cwfmedit/CWFMEdit.app build/Apps/

test: all
	python3 $(APP)/test/test_tnc.py
	python3 -B $(APP)/test/test_link.py
	bash $(APP)/test/arm_smoke.sh
	cmp $(APP)/KISSTNC.app $(OUT)
	sha256sum $(OUT)

test-bt:
	/usr/bin/python3 -B $(APP)/test/check_bt.py "$(BT)"

bt-baud:
	/usr/bin/python3 -B $(APP)/test/kit_baud.py "$(BT)" "$(BAUD)"

bt-info:
	/usr/bin/python3 -B $(APP)/test/kit_baud.py "$(BT)" --info

bt-profile:
	/usr/bin/python3 -B $(APP)/test/kit_baud.py "$(BT)" --profile

bt-roles:
	busctl --system get-property org.bluez /org/bluez/hci0 org.bluez.Adapter1 Roles
	busctl --system get-property org.bluez /org/bluez/hci0 org.bluez.LEAdvertisingManager1 SupportedInstances

telink-reference:
	bash archives/firmware/telink/build.sh

test-telink:
	bash archives/firmware/telink/test.sh

test-bt-mock:
	/usr/bin/python3 -B $(APP)/test/test_bt.py

test-link:
	python3 -B $(APP)/test/check_link.py "$(PORT)"

clean:
	rm -f $(OUT) $(APP)/KISSTNC.app $(APP)/kisstnc.elf $(APP)/kisstnc.bin $(APP)/kisstnc.map \
		$(APP)/kisstnc_assets.bin $(APP)/kisstnc_assets.h

.PHONY: demo-kiss
DEMO_SECONDS ?= 120
demo-kiss:
	mkdir -p build/telink-reference
	cd archives/firmware/telink && gcc -std=c11 -O2 -Wall -Wextra -Werror -fPIC -shared -DBRIDGE_TEST app_att.c spp.c test.c -o ../../../build/telink-reference/demo.so
	/usr/bin/python3 -B archives/firmware/telink/demo.py ./build/telink-reference/demo.so $(DEMO_SECONDS)
