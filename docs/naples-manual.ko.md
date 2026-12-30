<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->

# 드라이버, 이미지 합치기, 설치: 직접 확인하며 따라 하기

[English](naples-manual.md) · [설치 설명서](naples-install.ko.md)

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

BB10은 큰 파일을 저장할 때 여러 조각으로 나누어 놓습니다. 조각 수는 폰마다 다릅니다. 같은 Q10인데 한 대는 93개, 다른 한 대는
1,682개였습니다. **사용자가 합칠 필요는 없습니다.** 다음 순서로 저절로 됩니다.

1. 설치 프로그램이 폰의 `/var/bb2droid/emmc`에 이미지 파일 5개를 만듭니다.
2. 폰의 [`emmc-map`](../bb10/emmc-map/README.md)이 각 조각의 위치를 적은 지도를 만들고, 설치 프로그램이 그 지도를 부팅 파일에
   넣습니다.
3. 안드로이드를 켤 때 `q20-emmc-init`이 지도를 읽고, 리눅스의
   [dm-linear](https://docs.kernel.org/admin-guide/device-mapper/linear.html)(공식 문서, 영어)로 조각을 이어 하나의 디스크처럼
   만듭니다. 파일을 옮기거나 다시 쓰지 않습니다.

| Naples 버전 | 다룰 수 있는 조각 수 |
|---|---|
| 0.2.1까지 | 256개. 넘으면 설치가 멈추거나 안드로이드가 켜지지 않습니다 |
| 그다음 버전부터 | 8,192개. 그중 안드로이드가 쓰는 파일(userdata, marker)은 4,096개 |

조각 수는 설치 기록 파일에 `The image files lie in 1682 pieces of the internal storage.`처럼 남습니다. 기록 파일은 홈 폴더의
`.config/bb2droid/logs`에 있고 이름이 `easy-`로 시작합니다. 한도를 넘으면 이미지를 보내기 전에
멈추고 이유를 알려 줍니다. 1,682개와 8,192개는 컴퓨터에서 시험했고, **조각이 많은 실제 폰에서는 아직 확인하지 못했습니다.**

## 설치

[설치 설명서](naples-install.ko.md)를 1단계부터 따라 합니다. 터미널로 직접 하려면 압축을 푼 폴더에서 실행합니다.

| 할 일 | Mac | Windows |
|---|---|---|
| 폰 상태만 보기 (바꾸지 않음) | `python3 installer/bb2droid status` | `py -3 installer\bb2droid status` |
| 삭제 | `python3 installer/bb2droid uninstall` | `py -3 installer\bb2droid uninstall` |

옵션 전체는 `--help`와 [installer/README.md](../installer/README.md)(영어)에 있습니다.
