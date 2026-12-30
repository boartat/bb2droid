<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->

# 블랙베리 Q10 루팅 설명서

[설치 설명서로 돌아가기](naples-install.ko.md)

Naples를 설치하기 전에 한 번만 합니다. **AutoRoot는 다른 사람이 만든 도구입니다.** 이 문서는 사용 순서를 우리말로 새로 쓴 것이고,
파일은 들어 있지 않습니다. 어려우면 [AI에게 이 문서를 읽히고](naples-install.ko.md#aillm의-도움을-받아-설치하기-권장) 한
단계씩 물어보며 하는 것을 권합니다. 공식 설명은 [AutoRoot V4 페이지](https://bb10.root.sx/blog/autoroot-v4)에 있으며, 이 문서와 다르면
공식 설명을 따릅니다.

> **꼭 읽습니다**
> - **폰의 내용이 모두 지워집니다.** 사진, 연락처, 문서를 먼저 컴퓨터에 옮깁니다.
> - 실패하면 폰이 켜지지 않을 수 있습니다. 책임은 사용자에게 있습니다.
> - 이 순서는 공식 설명, 도구의 소스, 다른 사용자의 기록을 바탕으로 정리했습니다. 처음부터 끝까지 다시 시험한 문서는 아닙니다.
> - **BlackBerry ID가 로그인되어 있으면 먼저 설정 > BlackBerry Protect를 끕니다.** 서버가 종료되어, 초기화한 뒤 잠기면 풀기
>   어렵습니다. 끌 수 없으면 진행하지 않습니다.

## 어떤 컴퓨터로 할지

| 컴퓨터 | 권장 | 이유 |
|---|---|---|
| **Windows 10/11** | **권장** | 끝까지 성공한 [사용자 기록](https://github.com/bb10root/bb10mt/issues/7)이 있습니다(블랙베리 클래식) |
| Mac | 권장하지 않음 | 도구 개발자가 Mac에서는 시험하지 못했습니다. 설치는 되었지만 루팅이 되지 않았다는 보고가 있습니다(인텔 Mac) |

루팅만 Windows에서 하고, Naples 설치는 Mac에서 해도 됩니다.

## 준비물

- 블랙베리 Q10 **SQN100-3**, 배터리 50% 이상, 데이터 전송이 되는 USB 케이블
- 컴퓨터의 빈 공간 약 20GB
- [AutoRoot V4 페이지](https://bb10.root.sx/blog/autoroot-v4) 아래쪽의 `autoroot_v4.zip`
- Q10용 BB10 10.3.3.3216 오토로더: `Q10_10.3.03.3216_SQN100-1-2-3-4-5.exe` (약 3GB)

오토로더(autoloader)는 BB10을 새로 설치하는 파일이며 BlackBerry의 저작물이라 여기서 제공하거나 연결하지 않습니다. 이름이 `Q10`으로 시작하고
`SQN100`이 들어 있는지 꼭 확인합니다. **Z30, Classic, Passport용 파일을 쓰면 안 됩니다.**

## Windows

### 1. 파일 준비하기

1. `C:\q10root` 폴더를 만들고 `autoroot_v4.zip`의 압축을 그 안에 풉니다.
2. 오토로더 파일도 같은 폴더에 넣습니다. `bb10mt.exe`, `patch.txt`, 오토로더가 한 폴더에 보이면 됩니다.
3. BlackBerry USB 드라이버가 없으면 설치합니다. 없으면 3번에서 "Could not connect to BlackBerry Device Manager"가 나옵니다.

`patch.txt`는 고치지 않습니다. 기본 설정에 루팅과 접속 기능이 이미 켜져 있습니다. 이 설정은 페이스북, 트위터처럼 더는 쓰기 어려운
BB10 앱 몇 개도 지웁니다.

### 2. 루팅된 설치 파일 만들기

1. `C:\q10root` 폴더를 열고, 위쪽 주소 칸에 `cmd`를 입력한 뒤 Enter를 누릅니다. 검은 창이 열립니다.
2. 아래 한 줄을 붙여 넣고 Enter를 누릅니다.

```
bb10mt.exe batch -i Q10_10.3.03.3216_SQN100-1-2-3-4-5.exe -s patch.txt -o out
```

끝나면 `out` 폴더에 이름이 `_os.exe`와 `_radio.exe`로 끝나는 파일이 생깁니다.

### 3. 폰에 넣기

**여기서부터 폰의 내용이 지워집니다.** 끝날 때까지 케이블을 뽑지 않습니다.

1. `_os.exe`로 끝나는 파일을 **먼저** 실행하고 폰을 연결합니다. 폰을 찾지 못하면 폰을 완전히 끈 뒤 다시 연결합니다.
2. 100%까지 진행된 뒤 끝에 오류가 나옵니다. **이 오류는 정상입니다.** 공식 설명에도 그렇게 적혀 있습니다.
3. 바로 이어서 `_radio.exe`로 끝나는 파일을 실행합니다. `Done`이 나오면 끝입니다.

### 4. 루팅 확인하기

1. 폰이 켜지면 몇 분 기다립니다. 첫 부팅은 오래 걸립니다.
2. **BlackBerry World를 한 번 엽니다.** 화면이 계속 돌기만 해도 괜찮습니다. 이 앱이 열려야 루팅이 시작됩니다.
3. 루팅 완료 알림이 나오면 성공입니다.

### 5. Naples 설치로 넘어가기

[AutoRoot V4 페이지](https://bb10.root.sx/blog/autoroot-v4)에서 열쇠 파일(SSH key) `id_rsa4x`를 받아 **다운로드** 폴더에 두고,
[설치 설명서의 2단계](naples-install.ko.md)로 갑니다.

## Mac

**Windows 컴퓨터를 빌릴 수 있으면 그쪽을 권합니다.** 아래는 도구의 소스와 다른 사용자의 기록으로 정리한 순서이고, Q10에서 다시
확인하지 못했습니다.

1. `autoroot_v4.zip`의 압축을 풀고, 오토로더를 같은 폴더에 넣습니다.
2. 터미널에 `cd`와 빈칸을 입력하고, 그 폴더를 창으로 끌어다 놓은 뒤 Enter를 누릅니다.
3. 루팅된 파일을 만듭니다. 인텔 Mac에서는 `aarch64`를 `x64`로 바꿉니다.

```
./bb10mt_aarch64_darwin batch -i Q10_10.3.03.3216_SQN100-1-2-3-4-5.exe -s patch.txt -o out
```

4. macOS가 실행을 막으면 시스템 설정 > 개인정보 보호 및 보안에서 "그래도 허용"을 누르고 다시 실행합니다.
5. 케이블을 뽑고 폰을 완전히 끕니다. 아래 명령을 **먼저** 실행합니다. `.exe`는 Mac에서 실행되지 않으므로 `out` 폴더의 다른 두 파일을
   넣습니다. **여기서부터 폰의 내용이 지워집니다.**

```
./bb10mt_aarch64_darwin flash -i out/Q10_10.3.03.3216_SQN100-1-2-3-4-5.0.unsigned,out/Q10_10.3.03.3216_SQN100-1-2-3-4-5.1.signed
```

6. "Connecting to BootROM"이 나오면 꺼진 폰을 연결합니다. 반응이 없으면 전원 버튼을 짧게 누릅니다.
7. 끝나면 Windows의 4번과 같이 BlackBerry World를 한 번 열고 알림을 확인합니다.

## 문제가 생겼을 때

| 증상 | 해결 방법 |
|---|---|
| "Could not connect to BlackBerry Device Manager" | BlackBerry USB 드라이버를 설치하고 다시 합니다 |
| "Connecting to BootROM"에서 멈춤 | 도구를 켜 둔 채 케이블을 뽑고, 폰을 완전히 끈 뒤 다시 연결합니다 |
| 루팅 알림이 나오지 않음 | BlackBerry World를 한 번 열고 몇 분 기다립니다 |
| BlackBerry World가 보이지 않음 | 파일이 온전히 들어가지 않았을 수 있습니다. Windows에서 다시 합니다 |
| 빨간 불이 깜박이고 켜지지 않음 | 고치지 않은 원래 오토로더를 Windows에서 실행해 BB10을 다시 설치합니다 |

도구의 다른 기능은 쓰지 않습니다. 특히 `nuke`는 폰을 통째로 지우는 명령입니다.

`id_rsa4x`는 누구나 받을 수 있는 열쇠(SSH key)입니다. 루팅한 폰을 모르는 컴퓨터나 공용 Wi-Fi에 연결하지 않습니다.

루팅 도구의 문제는 [bb10mt 저장소](https://github.com/bb10root/bb10mt/issues)에, Naples의 문제는
[우리 저장소](https://github.com/boartat/bb2droid/issues)에 남깁니다.
