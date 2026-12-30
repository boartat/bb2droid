<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->

# Naples 개발자용 문서: 드라이버, 이미지, 수동 설치

[English](naples-manual.md) · **[처음이라면 초보자용 설치 설명서](naples-install.ko.md)**

명령어와 SSH에 익숙한 분을 위한 문서입니다. [설치 프로그램이 안 될 때](#설치-프로그램이-안-될-때) 이미지로 직접 설치하는 방법도 있습니다.

이 저장소의 배포 파일에는 **안드로이드 이미지와 설치 프로그램만** 들어 있습니다. 나머지는 각 도구의 공식 문서를 따릅니다. 이 문서는
어떤 순서로 무엇을 보면 되는지 정리한 것입니다. 공식 문서와 다르면 공식 문서를 따릅니다.

| 순서 | 할 일 | 볼 문서 | 직접 해야 하나요 |
|---|---|---|---|
| 1 | 폰 루팅 | [AutoRoot V4](https://bb10.root.sx/blog/autoroot-v4)(공식, 영어) · [한국어 순서](naples-root.ko.md) | 예 |
| 2 | 그래픽 드라이버 | [드라이버가 있는 저장소](https://github.com/AdrianDC/proprietary_vendor_sony) · 아래 [그래픽 드라이버](#그래픽-드라이버) | 자동. 안 될 때만 직접 |
| 3 | 설치 | [설치 설명서](naples-install.ko.md) | 예 |
| 4 | 이미지 합치기 | 아래 [이미지 합치기](#이미지-합치기) | 아니요. 폰이 합니다 |

## 그래픽 드라이버

퀄컴 Adreno 225 드라이버입니다. 다른 회사의 파일이고 다시 배포해도 된다는 허가를 찾지 못해서 **이 저장소와 배포 파일에는 없습니다.**
받아서 써도 되는지는 각자 판단합니다.

**보통은 할 일이 없습니다.** `Install Naples`가 아래 저장소에서 파일 10개를 받아 크기와 SHA-256을 확인하고, 컴퓨터에 만든 이미지
복사본에 넣습니다.

자동으로 받지 못하면(예: 인터넷이 막힌 컴퓨터) 이렇게 합니다.

1. 아래 표의 파일 10개를 받습니다. 링크를 열고 "Download raw file"을 누릅니다. **링크에 적힌 버전 그대로** 받아야 합니다.
2. 파일 이름을 바꾸지 않고 다음 폴더에 모두 넣습니다. 폴더가 없으면 만듭니다.
   - Windows: `C:\Users\사용자이름\.config\bb2droid\cache\gpu-driver`
   - Mac: 홈 폴더의 `.config/bb2droid/cache/gpu-driver`
3. 설치 파일을 다시 엽니다. 10개가 모두 맞으면 인터넷에서 받지 않고 이 파일을 씁니다. 틀린 파일은 쓰지 않고 다시 받으려고 합니다.

| 파일 | 크기(바이트) | SHA-256 | 받는 곳 |
|---|---|---|---|
| `libEGL_adreno.so` | 153,724 | `67c2403531305cbcae9992c3ea7b347c33a4254c48c14c3b2d09631f75e4728d` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libEGL_adreno.so) |
| `libGLESv2_adreno.so` | 1,009,168 | `e517b3cfb189c504caf6d66f04ffe22808d7f756f302fc7c757dbb2d5ff707a0` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libGLESv2_adreno.so) |
| `libGLESv1_CM_adreno.so` | 202,132 | `ccf713b8608fbe82174102ab5354323cb3b34f13ca009551bbb8929c65bc282f` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libGLESv1_CM_adreno.so) |
| `eglsubAndroid.so` | 38,128 | `f5fafdd1d7ba712d321083accd90ded4e0889f59758a934a9e191ff0d7984873` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/9f5a81ba2ec1a3f95e5869678ee7ea0fedbc794a/blue-common/proprietary/vendor/lib/egl/eglsubAndroid.so) |
| `libq3dtools_adreno.so` | 558,712 | `079a0360cfd1dbbdb7946acba008208befdc6d86311fd32c5daeb03b8fcb5cbc` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libq3dtools_adreno.so) |
| `libGLESv2S3D_adreno.so` | 66,756 | `eba2b41d2205fcb5a793eac20e7237dac0efab64e721bcae0897e95b308c740d` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libGLESv2S3D_adreno.so) |
| `libgsl.so` | 63,060 | `33c4dc4fe91785091df6ad5ba35aae923ddc5d79463facedcb54d42dbfe051bb` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/libgsl.so) |
| `libadreno_utils.so` | 5,252 | `ee7ff1371b107ffb3031c566ee61e87e4a1feadc4949fae05bb2979c388d0461` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/libadreno_utils.so) |
| `libsc-a2xx.so` | 1,555,644 | `7651483b696c22396f3886e1c10c61549c278017b3fd83046ba9f8a33b1e3847` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/libsc-a2xx.so) |
| `libstlport.so` | 243,260 | `977a9eb08e014b6c67f8f79778e81ff2a6705c8397ac6290faf21bc67739e119` | [열기](https://github.com/AdrianDC/proprietary_vendor_sony/blob/9f5a81ba2ec1a3f95e5869678ee7ea0fedbc794a/blue-common/proprietary/vendor/lib/libstlport.so) |

SHA-256은 Windows에서 `certutil -hashfile 파일이름 SHA256`, Mac에서 `shasum -a 256 파일이름`으로 확인합니다.

## 이미지 합치기

BB10은 큰 파일을 내장 저장소의 여러 구간에 나누어 저장할 수 있습니다. 연속된 구간 하나를 **익스텐트(extent)**라고 하고, 파일이 여러 익스텐트로
흩어진 상태를 **단편화(fragmentation)**라고 합니다. 익스텐트 수는 폰마다 다릅니다. **사용자가 합칠 필요는 없습니다.** 다음 순서로 저절로 됩니다.

1. 설치 프로그램이 폰의 `/var/bb2droid/emmc`에 이미지 파일 5개를 만듭니다.
2. 폰의 [`emmc-map`](../bb10/emmc-map/README.md)이 각 익스텐트의 위치를 적은 지도(extent map)를 만들고, 설치 프로그램이 그 지도를 부팅 파일에
   넣습니다.
3. 안드로이드를 켤 때 `q20-emmc-init`이 지도를 읽고, 리눅스의
   [dm-linear](https://docs.kernel.org/admin-guide/device-mapper/linear.html)(공식 문서, 영어)로 익스텐트를 이어 하나의 디스크처럼
   만듭니다. 파일을 옮기거나 다시 쓰지 않습니다.

| Naples 버전 | 다룰 수 있는 익스텐트 수 (파일 5개 합계) |
|---|---|
| 0.2.1까지 | 256개. 넘으면 설치가 멈추거나 안드로이드가 켜지지 않습니다 |
| 0.2.2부터 | 8,192개. 그중 안드로이드가 쓰는 파일(userdata, marker)은 4,096개 |

익스텐트 수는 설치 기록 파일에 `The image files lie in 1682 pieces of the internal storage.`처럼 남습니다(`pieces`가 익스텐트입니다). 기록 파일은 홈 폴더의
`.config/bb2droid/logs`에 있고 이름이 `easy-`로 시작합니다. 한도를 넘으면 이미지를 보내기 전에
멈추고 이유를 알려 줍니다.

지금까지 확인한 Q10은 두 대입니다.

| Q10 | 익스텐트 수 | 결과 |
|---|---|---|
| 시험한 폰, 첫 설치 (2026-12-28) | 93개 | 안드로이드 켜짐 |
| 시험한 폰, 0.2.2와 0.2.3 (2026-12-31) | 78개 | 안드로이드 켜짐 |
| 제보된 폰, 루팅 후 거의 쓰지 않음, 0.2.1 (2026-12-30) | 1,682개 | 한도 256개를 넘어 설치 거부 |

1,682개와 8,192개는 컴퓨터에서 실제 `q20-emmc-init`과 device mapper로 시험해 통과했습니다. 그래서 제보된 폰도 0.2.2 이상에서는 설치될 것으로 봅니다.
다만 **익스텐트가 그렇게 많은 실제 폰에서는 아직 확인하지 못했습니다.** 제보된 폰이 왜 그렇게 단편화되었는지는 모릅니다. 거의 쓰지 않은 폰이었으므로
오토로더(autoloader)로 다시 밀어도 줄어든다는 보장이 없습니다. 자료도 모두 지워지니, 밀지 말고 0.2.2 이상으로 설치합니다.

## 설치 프로그램이 안 될 때

아래로 갈수록 직접 하는 일이 많습니다. A에서 해결되면 B와 C는 필요 없습니다. 명령은 Mac의 zsh 기준이고, **설치 zip(`Naples-0.2.3-Q10.zip`)의
압축을 푼 폴더**에서 실행합니다. `Naples-0.2.3-Q10-images.zip`에는 이미지만 있습니다. 폰에 놓을 도구(`emmc-map`, `handoff-loader`,
`boot-chooser.sh` 등)와 스크립트는 설치 zip에 있으므로 설치 zip도 받습니다. 두 zip의 이미지는 같은 파일입니다.

| 방법 | 언제 | 확인한 범위 |
|---|---|---|
| A. 명령줄로 설치 | 설치 창이 열리지 않거나 멈출 때 | 설치 창이 안에서 하는 일과 같습니다 |
| B. 드라이버만 직접 합치기 | 드라이버 단계에서 멈출 때, 이미지를 고쳐 쓸 때 | 컴퓨터에서 확인. 결과가 설치 프로그램이 만든 이미지와 SHA-256까지 같습니다 |
| C. SSH로 하나씩 설치 | 설치 프로그램이 폰에서 어떤 단계를 넘지 못할 때 | **코드에서 옮긴 순서입니다. 폰에서 손으로 해 보지는 않았습니다** |

먼저 어디에서 멈췄는지 기록을 봅니다. `~/.config/bb2droid/logs/`에서 이름이 `easy-`로 시작하는 파일입니다.

### A. 명령줄로 설치하기

설치 창은 `installer/bb2droid go --storage emmc --flavour dev`를 쉽게 감싼 것입니다. 다만 `go`는 vendor 이미지에 드라이버를 넣지 않으므로
먼저 드라이버가 든 릴리스 폴더를 만듭니다.

```sh
python3 - <<'EOF'
import os, sys
sys.path.insert(0, 'installer')
from lib import easy
cache = os.path.expanduser('~/.config/bb2droid/cache')
print(easy.with_driver('release', cache, print, lambda: None))
EOF
```

마지막 줄에 나온 폴더를 `R`에 넣고 실행합니다. `--dry-run`은 폰을 바꾸지 않습니다.

```sh
R=~/.config/bb2droid/cache/with-driver/87e939910779e534
python3 installer/bb2droid status --ssh-key ~/Downloads/id_rsa4x
python3 installer/bb2droid go --release $R --storage emmc --flavour dev --ssh-key ~/Downloads/id_rsa4x --dry-run
python3 installer/bb2droid go --release $R --storage emmc --flavour dev --ssh-key ~/Downloads/id_rsa4x --show-phone-output
```

| 상황 | 옵션 |
|---|---|
| 이전 실행이 끊겨 잠금(lock)이 남았습니다 | `--break-lock` |
| Boot Chooser 앱 설치에서 멈춥니다 | `--without-app`. 앱 대신 BB10을 켤 때마다 대화 상자가 나옵니다 |
| 배터리나 빈 공간을 읽지 못합니다 | `--skip-check battery`, `--skip-check space` |
| root로 SSH 접속이 안 되고 개발자 모드(Development Mode)의 `devuser`만 됩니다 | `~/.config/bb2droid/config`에 `ssh_key=…`, `login_user=devuser`, `root_helper=/base/bin/__root` |
| 다른 접속 방법을 씁니다 | 환경 변수 `BB2DROID_SSH`에 명령 하나를 받아 폰의 root 셸에서 실행하는 프로그램을 넣습니다 |

### B. 그래픽 드라이버를 이미지에 직접 합치기

배포하는 `vendor-emmc.img`에는 드라이버 자리에 표시(`NAPLES-GPU-PLACE <파일> <블록 번호>`)가 든 4,096바이트 블록이 들어 있습니다. 같은 크기의
실제 내용으로 바꾸면 됩니다. ext4를 마운트하거나 고칠 필요가 없습니다. 위 [그래픽 드라이버](#그래픽-드라이버)의 파일 10개를 한 폴더에
받은 뒤 실행합니다.

```sh
cat > fill-driver.py <<'EOF'
import shutil, sys
sys.path.insert(0, 'installer')
from lib import driverplaces, gpudriver
source, target, folder = sys.argv[1:]
driver = {entry[5]: data for entry, data in gpudriver.from_folder(folder)}
shutil.copyfile(source, target)
driverplaces.fill(target, driverplaces.find_places(target), driver)
EOF
python3 fill-driver.py release/vendor-emmc.img vendor-gpu.img ~/.config/bb2droid/cache/gpu-driver
shasum -a 256 vendor-gpu.img
```

0.2.3에서 나와야 하는 값은 `65a27cb93855f8e7a357f80550fa972216a69ea1ef76a430abd822e7cf39dfc7`입니다. SD카드용 `vendor.img`도 방법은 같습니다.

### C. SSH로 하나씩 설치하기

> 폰에서 손으로 해 보지 않은 순서입니다. 각 단계는 앞 조건을 스스로 확인하고 `result=ok`나 `result=fail why=…`로 답합니다. **`fail`이 나오면
> 다음으로 가지 않습니다.** 명령을 직접 고쳐 `/dev/emmc`에 쓰면 폰이 켜지지 않을 수 있습니다. 아래 스크립트는 일반 파일에만 씁니다.
> 처음 설치하는 폰 기준입니다. 이미 설치된 폰이면 `emmc zero userdata`가 **안드로이드의 앱과 파일을 지웁니다.**

폰은 개발자 모드를 켜고 잠금을 푼 상태로 연결합니다. 폰의 셸은 `printf`, `head`, `find`가 없는 ksh이므로 스크립트를 표준 입력으로 보냅니다.
아래 함수는 설치 프로그램이 쓰는 SSH 옵션과 호출 방법 그대로입니다.

```sh
KEY=~/Downloads/id_rsa4x
SH="ssh -i $KEY -o IdentitiesOnly=yes -o BindAddress=169.254.0.2 -o HostKeyAlgorithms=ssh-rsa
 -o PubkeyAcceptedKeyTypes=ssh-rsa -o KexAlgorithms=diffie-hellman-group14-sha1
 -o Ciphers=aes128-ctr -o MACs=hmac-sha1 root@169.254.0.1"
P=installer/phone; STG=/var/addons/bb2droid/stage
step() { cat $P/common.sh $P/step.sh | $=SH sh -s "$@"; }
fw()   { cat $P/common.sh $P/firmware.sh | $=SH sh -s "$@"; }
emmc() { $=SH sh $STG/emmc.sh "$@"; }
put()  { $=SH "umask 077; cat > $STG/$2 && cksum < $STG/$2" < "$1"; }
sha()  { shasum -a 256 "$1" | cut -d' ' -f1; }
writer() { step stage; cat $P/common.sh $P/emmc.sh > emmc.sh; put emmc.sh emmc.sh; step trust-stage emmc.sh; }
```

| 순서 | 할 일 | 명령 |
|---|---|---|
| 1 | 잠금과 준비 | `step lock` → `step prepare 0.2.3-naples dev` |
| 2 | 도구 놓기 | `step stage` → 도구 9개와 `settings.example`, `manifest`를 `put` → `step pre-files 이름=sha256 …` → `$=SH sh -s install < bb10/boot-chooser/device-install.sh` → `step done-files 이름=sha256 …` → `step marker-key` |
| 3 | sticky 비트 | `step sticky-check` → 필요하면 `step sticky` |
| 4 | 파일 5개 만들기 | `writer` → `step emmc-begin <system sha256> <vendor sha256> 4294967296` → `emmc create system 3221225472`, `vendor 268435456`, `userdata 4294967296`, `firmware 3145728`, `marker 1048576` |
| 5 | 이미지 보내기 | `send system release/system.img 3072` → `send vendor vendor-gpu.img 256` → `emmc marker write` → `emmc zero userdata 0 1` → `step emmc-done <system> <vendor> 4294967296 none` |
| 6 | Wi-Fi·블루투스 파일 | `writer` → `fw compose …`(아래) → `step fw-begin <header> <area>` → `emmc area <area>` → `step fw-done <header> <area>` |
| 7 | 익스텐트 지도(extent map) | `writer` → `emmc map` → `$=SH cat $STG/emmc.map > emmc.map` → `step emmc-done <system> <vendor> 4294967296 <지도 sha256>` |
| 8 | 부팅 파일 | 지도를 넣고(아래) `step stage` → `boot.bundle`, `emmc.map`, `manifest`를 `put` → `step pre-files …` → `$=SH sh -s bundle < bb10/boot-chooser/device-install.sh` → `step done-files …` → `step storage emmc` |
| 9 | Boot Chooser 앱 | `step stage` → `boot-chooser.bar`, `manifest`를 `put` → `$=SH sh -s app < bb10/boot-chooser/device-install.sh` → `step app-record` |
| 10 | 마무리 | `step finish` → `step chooser-check` → `step unlock` |
| 11 | 시험 실행 | `step chooser-go` → `step chooser-state`를 되풀이해 `last=rehearsal-ok`를 기다립니다(약 8분) |
| 12 | 안드로이드 시작 | `step arm` → `step auto` → `step chooser-go` |

- 2번의 도구 9개: `sha256-file`, `boot-chooser.sh`, `start.sh`, `handoff-loader`, `pmem-object`, `tzwdt-state`, `physmem-read`, `emmc-map`,
  `emmc-update`. 모두 `release/`에 있습니다.
- `manifest`는 한 줄에 `이름=sha256:바이트수`입니다. 2번에는 `sha256-file.cksum=<cksum>:<바이트수>`를, 9번에는 `release.json`에 있는 값으로
  `app.dname=…`과 `app.pkgid=…`를 더합니다.
- 4번과 5번의 `<system>`, `<vendor>`는 보내는 이미지의 SHA-256입니다. vendor는 드라이버를 합친 파일의 값입니다.

5번에서 이미지는 64MiB씩 보내고, 폰이 다시 읽어 SHA-256을 비교합니다. 끊기면 그 64MiB 구간부터 다시 보냅니다.

```sh
send() {  # send system release/system.img 3072
  for first in $(seq 0 64 $(($3 - 1))); do
    dd if="$2" of=run.bin bs=1048576 skip=$first count=64 2> /dev/null
    emmc put $1 $first 64 $(sha run.bin) < run.bin || return 1
  done
}
```

6번의 파일은 폰 안에서만 복사되고 컴퓨터로 나오지 않습니다. 허용하는 SHA-256 목록을 넘겨줍니다. 드라이버는 이미 vendor에 들어 있으므로 여기서는
넣지 않습니다. 답의 `header=`와 `area=` 값을 다음 명령에 씁니다.

```sh
PINS=$(python3 -c "import sys; sys.path.insert(0, 'installer'); from lib import profile; print(' '.join(profile.radio_pins()))")
fw compose $=PINS
```

8번에서 지도를 부팅 파일의 빈 자리에 넣습니다. 램디스크와 전체의 체크섬도 다시 계산합니다.

```sh
python3 - <<'EOF'
import sys
sys.path.insert(0, 'installer')
from lib import emmc
bundle, text = open('release/boot-emmc.bundle', 'rb').read(), open('emmc.map', 'rb').read()
open('boot.bundle', 'wb').write(emmc.fill_slot(bundle, text))
EOF
```

멈춘 단계를 다시 하거나 처음 상태로 돌리려면 `python3 installer/bb2droid uninstall`을 씁니다. 폰에 남은 `manifest`를 보고 놓은 것만 지웁니다.

### 코드에서 볼 곳

| 내용 | 파일 |
|---|---|
| 전체 순서(`run`, `step_…`) | [installer/lib/install.py](../installer/lib/install.py) |
| 시험 실행과 시작 | [installer/lib/go.py](../installer/lib/go.py) |
| 이미지 파일 쓰기(폰) | [installer/phone/emmc.sh](../installer/phone/emmc.sh) |
| 단계별 스크립트(폰) | [installer/phone/step.sh](../installer/phone/step.sh), [firmware.sh](../installer/phone/firmware.sh) |
| 드라이버 자리 | [installer/lib/driverplaces.py](../installer/lib/driverplaces.py), [gpudriver.py](../installer/lib/gpudriver.py) |
| 부팅 파일의 지도 자리 | [installer/lib/emmc.py](../installer/lib/emmc.py) |
| 처음부터 빌드 | [docs/building.md](building.md) |

## 설치

[설치 설명서](naples-install.ko.md)를 1단계부터 따라 합니다. 터미널로 직접 하려면 압축을 푼 폴더에서 실행합니다.

| 할 일 | Mac | Windows |
|---|---|---|
| 폰 상태만 보기 (바꾸지 않음) | `python3 installer/bb2droid status` | `py -3 installer\bb2droid status` |
| 삭제 | `python3 installer/bb2droid uninstall` | `py -3 installer\bb2droid uninstall` |

옵션 전체는 `--help`와 [installer/README.md](../installer/README.md)(영어)에 있습니다.
