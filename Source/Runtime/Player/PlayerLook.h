#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "HIKARI/Extend/World.h"

namespace Project_TD2_2 {

// プレイヤーの見た目：人の形の模型（Assets/Models/PlayerV2/PlayerV2.gltf。骨 SoftHuman_Rig）を、プレイヤーの子の
// 物体に置き、速さと状態でクリップを流し（待機・歩き・走り・回避・食らった時）、加速と旋回で上体を傾ける。撃つ・吸う間は
// 上半身にひょうたんを抱える動き（攻撃・吸い込みのクリップ）を重ね、ひょうたんを両手の間に持たせる。ふだんは背中に負う。
// 規則（当たり・動き）には触れない。プレイヤーの物体に付ける。
struct PlayerLookSpring {
    float angle = 0.0f;    // 度
    float velocity = 0.0f; // 度/秒
};

// 検査器の並び：よく触るのは「全体」の倍率だけで、最初に開いているのもこの組だけ。細かい値は意味ごとの組（最初は閉じる）、
// ふつう触らない値は「内部」。場面に保存されているのは bodyObject だけ（ほかは既定値で動く）。
struct PlayerLook : HIKARI::Component {
    HIKARI_COMPONENT(PlayerLook, "プレイヤーの見た目（骨と動き・ひょうたんの持ち方）")

    // ---- 全体（よく触る倍率）
    FIELD(bool, enabled, true, "有効", HIKARI::Group("全体"))
    NOTE("よく触るのはこの組の倍率（1 がいまの見た目）。細かい値は下の閉じた組。")
    FIELD(
        float, motionSpeed, 1.0f, "動きの速さ（倍）", HIKARI::Range(0.25f, 3.0f), HIKARI::Step(0.01f),
        HIKARI::Tip("待機・歩き・走りのクリップの再生の速さに掛ける。回避はローリングの長さに合わせるので変わらない。"))
    FIELD(float, swayStrength, 1.0f, "傾きの強さ（倍）", HIKARI::Range(0.0f, 3.0f), HIKARI::Step(0.01f),
          HIKARI::Tip("加速と旋回で上体が傾く量に掛ける。0 で傾かない。"))
    FIELD(float, swaySpeed, 1.0f, "傾きの速さ（倍）", HIKARI::Range(0.25f, 3.0f), HIKARI::Step(0.01f),
          HIKARI::Tip("上体のばねの速さに掛ける。下げるとゆっくり重く揺れ戻り、上げると軽く素早く戻る。"))
    FIELD(float, bodyScale, 1.45f, "模型の大きさ（倍）", HIKARI::Range(0.5f, 3.0f), HIKARI::Step(0.01f),
          HIKARI::Tip(
              "見た目の模型（bodyObject）の大きさ。1 で模型のまま（身長 1.74 m）。足元はそのままで上へ大きく"
              "なる。両手・背中・口元からのひょうたんのずらしも同じ倍率で伸ばす。当たりはこの項目に付いて来ない："
              "動きの衝突は場の Player の当たりの型（ColliderComponent）、ボスから見た当たりは Boss.playerHitLow・"
              "playerHitHigh・playerHitRadius、走りから止まる滑りは Player.stopSlideDistance で、どれも 1.45 倍に"
              "合わせてある。ひょうたんの大きさは Gourd.height・radius。"))

    // ---- 動き（クリップを替える速さと、再生の速さ）
    FIELD(float, blendSeconds, 0.28f, "切り替えの混ぜ（秒）", HIKARI::Range(0.0f, 2.0f), HIKARI::Group("動き", false),
          HIKARI::Tip("待機・歩き・走りのクリップを替える時に混ぜる長さ。"))
    FIELD(float, blendReadyWeight, 0.9f, "次の切り替えを待つ混ぜの進み（0〜1）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("クリップを混ぜている途中で次のクリップへ替えると、姿が 1 フレームで跳ぶ（混ぜの途中の姿からは"
                      "混ぜ直せない）。前の混ぜがこの割合まで進むまで、待機・歩き・走り・止まる動きへ替えるのを待つ。"
                      "1 で混ぜ終わるまで待つ、0 で待たない（跳ぶ）。回避・食らった動きは待たずにすぐ替える。"))
    FIELD(float, dodgeBlendSeconds, 0.06f, "回避に入る混ぜ（秒）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, dodgeRollEndTime, 0.6269f, "回避：ローリングの終わりに来るクリップの進み（0〜1）",
          HIKARI::Range(0.1f, 1.0f),
          HIKARI::Tip(
              "ローリングの全体（Player の rollFrames）で、回避のクリップをここまで流す（小さくすると遅く転がる）。"
              "いまのクリップは、移動の終わりの少し後（34 F）で屈んで転がり終え、硬直の間に立ち上がり始め、残りで"
              "待機の足の置き場へ踏み替える。残りは、入力が無ければ同じ速さで流し切り、待機へ混ぜる。入力があればすぐ"
              "歩き・走りへ混ぜる。1 でローリングの間にクリップを流し切る。クリップと組で決まる値なので、クリップを"
              "作り直したら組み立ての記録の値に合わせる。"))
    FIELD(float, dodgeExitSeconds, 0.05f, "回避の立ち上がりから待機へ混ぜる長さ（秒）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("回避のクリップの残りがこの長さになった所から待機へ混ぜる。クリップの終わりは待機の初めの姿に"
                      "そろえてあり、終わりの手前で足を踏み替える。長くすると踏み替えの途中から混ぜ始め、足が床を"
                      "滑る（0.15 では 0.3 m ほど）。"))
    FIELD(
        float, turnSnapSpeed, 1500.0f, "向きの跳びとみなす回る速さ（度/秒）", HIKARI::Range(100.0f, 100000.0f),
        HIKARI::Tip("体の向きがこれより速く変わったら（回避の始まり・撃つ向きへそろえる・食らって向き直るなど、規則が"
                    "向きを一度に替える時）、模型だけ前の向きに残し、turnCatchSeconds で追いつかせる。ふだんの振り向き"
                    "（Player の turnSpeed）より大きくする。"))
    FIELD(float, turnCatchSeconds, 0.16f, "向きの跳びに模型が追いつく長さ（秒）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("0 で追いつかせない（模型も一度に向きを替える）。"))
    FIELD(
        float, dodgeTurnCatchSeconds, 0.05f, "回避の入りで模型が向きに追いつく長さ（秒）", HIKARI::Range(0.0f, 1.0f),
        HIKARI::Tip("回避は入った tick に転がる向きへ体を向け、初めの数 F で大きく進む（1 F に 0.3 m）。"
                    "turnCatchSeconds のままだと、模型が横・後ろを向いたまま転がり出して足が流れる。0 で一度に向く。"))
    FIELD(float, hitTurnCatchSeconds, 0.08f, "食らって向き直る時に模型が追いつく長さ（秒）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("のけぞり・吹っ飛びで、規則が体を攻撃の来た向きへ一度に向けた時。0 で一度に向く。"))
    FIELD(float, hitBlendSeconds, 0.08f, "食らった時の動きに入る混ぜ（秒）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("のけぞり・吹っ飛び・着地・起き上がり・死の動きへ替える時の混ぜ。"))
    FIELD(float, moveStartSpeed, 0.6f, "歩き出す速さ（m/s）", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Tip("これより速く動くと歩きのクリップへ替える。"))
    FIELD(float, runStartSpeed, 2.4f, "走りに入る速さ（m/s）", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, switchMargin, 0.3f, "戻る時の差（m/s）", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Tip("入る速さよりこれだけ遅くなってから、一つ前のクリップへ戻す（境目で行き来しない）。"))
    FIELD(float, moveClipSpeed, 1.18f, "歩きのクリップの 1 倍の速さ（m/s、模型の大きさ 1 倍で）",
          HIKARI::Range(0.1f, 50.0f),
          HIKARI::Tip("この速さ × 模型の大きさ（bodyScale）で動く時に、歩きのクリップを 1 倍で流す（速さに比例して"
                      "再生を速める）。接地した足が後ろへ流れる速さを、1 倍の模型から測った値（動捕の歩きは、着いた足を"
                      "地面に留める直しで 1.18 m/s にそろえてある）。"))
    FIELD(float, runClipSpeed, 3.214f, "走りのクリップの 1 倍の速さ（m/s、模型の大きさ 1 倍で）",
          HIKARI::Range(0.1f, 50.0f),
          HIKARI::Tip("この速さ × 模型の大きさ（bodyScale）で動く時に、走りのクリップを 1 倍で流す。走りのクリップは"
                      "旧い走りの脚に動捕の上体を載せ、歩幅を 0.87 倍に詰めて、着いた足が地面に対して 3.214 m/s で"
                      "後ろへ流れるようにそろえてある（5.2 m/s で再生 1.12 倍・約 2.55 歩/秒。走りのクリップを"
                      "作り直したら、組み立ての記録の速さに合わせる）。"))
    FIELD(float, stopMinRunSeconds, 0.4f, "止まる動きを出す走りの長さ（秒）", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Tip("これより長く走ってから止まった時だけ、踏ん張って止まるクリップ（stopClip）を流す。短い時は"
                      "待機へ混ぜるだけ。"))
    FIELD(float, stopBlendSeconds, 0.1f, "止まる動きに入る混ぜ（秒）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, stopExitSeconds, 0.35f, "止まる動きの終わりの手前から待機へ混ぜる長さ（秒）",
          HIKARI::Range(0.0f, 2.0f))

    // ---- 上体の傾き（加速と旋回で傾くばね）
    FIELD(float, leanPerAccel, 1.6f, "前後の傾き（度 / m/s²）", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Group("上体の傾き", false), HIKARI::Tip("前後の加速 1 m/s² あたりに傾ける角度。"))
    FIELD(float, bankPerAccel, 1.4f, "左右の傾き（度 / m/s²）", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Tip("横の加速（旋回を含む）1 m/s² あたりに内側へ傾ける角度。"))
    FIELD(float, tiltMax, 14.0f, "傾きの上限（度）", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, leanFrequency, 3.2f, "戻る速さ（Hz）", HIKARI::Range(0.1f, 20.0f),
          HIKARI::Tip("ばねの速さ。小さいほどゆっくり戻る（全体の「傾きの速さ」が掛かる）。"))
    FIELD(float, leanDamping, 0.75f, "収まり（1 で揺れ返さない）", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, rideLeanPerSpeed, 0.6f, "筋斗雲：速さで前へ倒す（度 / m/s）", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Tip("筋斗雲に乗っている間、水平の速さ 1 m/s あたり前へ倒す角度（風に向かって構える）。"))
    FIELD(float, rideLeanPerAccel, 0.3f, "筋斗雲：前後の傾き（度 / m/s²）", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Tip("乗っている間の、前後の加速 1 m/s² あたりの角度。飛ぶ加速は歩きより大きいので小さめ。"))
    FIELD(float, rideBankPerAccel, 0.45f, "筋斗雲：左右の傾き（度 / m/s²）", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Tip("乗っている間の、横の加速（旋回を含む）1 m/s² あたりに内側へ傾ける角度。"))
    FIELD(float, rideTiltMax, 24.0f, "筋斗雲：傾きの上限（度）", HIKARI::Range(0.0f, 60.0f))

    // ---- ロックオン中の足運び（ボスを向いたまま、横・後ろへ進む時）
    FIELD(float, strideTwistMax, 55.0f, "脚を進む向きへひねる上限（度）", HIKARI::Range(0.0f, 90.0f),
          HIKARI::Group("ロックオン中の足運び", false),
          HIKARI::Tip("ロックオン中（走る入力なし）に体の向きと違う方へ進む時、腰から下を進む向きへこの角度までひねり、"
                      "背骨 3 本で上半身をボスの方へ戻す。0 でひねらない。"))
    FIELD(float, strideBackAngle, 115.0f, "後ろ歩きにする角度（度）", HIKARI::Range(90.0f, 180.0f),
          HIKARI::Tip("体の向きと進む向きがこれより開くと、後ろ歩き・後ろ走りのクリップにし、脚は真後ろからひねる。"))
    FIELD(float, strideBackMargin, 20.0f, "前歩きへ戻る時の差（度）", HIKARI::Range(0.0f, 60.0f),
          HIKARI::Tip("後ろ歩きから前歩きへは、後ろ歩きにする角度よりこれだけ閉じてから戻す（境目で行き来しない）。"))
    FIELD(float, strideTwistSeconds, 0.12f, "ひねりを追う長さ（秒）", HIKARI::Range(0.0f, 1.0f))

    // ---- 地上で吸う間の踏ん張り（c-50970a）：下の体を踏ん張る構え（absorbBraceClip）にし、向きを変える時は上半身が
    // 先に回って脚が残り、差が開いたら足を踏み替えて追う（absorbStepClip）。上半身は背中から取り出す動き
    // （absorbDrawClip）から構えへ。吸えている速さで胸を前へ引かれて震え、斬撃を噛む・呑み込むと弾かれる。
    FIELD(float, absorbStanceBlendSeconds, 0.18f, "構え・足踏みへ替える混ぜ（秒）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Group("吸い込みの踏ん張り（地上）", false),
          HIKARI::Tip("吸い始めに歩き・待機から構えへ、足踏みと構えの間を替える時の混ぜ。筋斗雲に乗ったまま吸う間は"
                      "使わない（乗る構えの上に absorbClip を重ねる）。"))
    FIELD(float, absorbDrawSeconds, 0.28f, "背中から取り出す長さ（秒）", HIKARI::Range(0.05f, 2.0f),
          HIKARI::Tip("吸い始めにひょうたんが背中にある時、右手で取って両手で構えるまでの長さ。吸う力は構えの前隙"
                      "（Gourd.absorbWindupFrames）の後に出るので、取る所（absorbDrawGrabTime）がその頃に来る長さにする。"
                      "もう手に持っている時（撃った後に抱えている間）は取り出さずに構える。"))
    FIELD(float, absorbDrawGrabTime, 0.536f, "取り出し：右手がひょうたんを取る所（進み 0〜1）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("取り出しのクリップは回復のクリップの初めを縮めたもの。右手が背中のひょうたんに届く所で持ち替える。"))
    FIELD(float, absorbDrawBothHandsTime, 0.80f, "取り出し：左手が添えて両手で持つ所（進み 0〜1）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("ここから gourdCarrySeconds で、右手から両手の間へひょうたんを動かす。"))
    FIELD(float, absorbDrawCarryWidth, 0.08f, "取り出し：背中から右手への持ち替えに使う幅（進み）",
          HIKARI::Range(0.0f, 0.5f))
    FIELD(float, absorbStepStartDegrees, 28.0f, "脚が残る角度がこれを超えたら踏み替える（度）",
          HIKARI::Range(0.0f, 90.0f),
          HIKARI::Tip("向きを変える時、上半身と模型は体の向きへ回り、腰から下は前の向きに残る（腰を残し、背骨 3 本で"
                      "上半身を戻す）。その差がこれを超えたら足踏みのクリップにして、脚を体の向きへ追わせる。"))
    FIELD(float, absorbStepEndDegrees, 4.0f, "踏み替えを終える角度（度）", HIKARI::Range(0.0f, 45.0f),
          HIKARI::Tip("脚が残る角度がこれより小さくなり、absorbStepMinSeconds 以上踏んだら構えに戻す。"))
    FIELD(float, absorbStepTurnSpeed, 300.0f, "踏み替える間に脚が向きを追う速さ（度/秒）",
          HIKARI::Range(10.0f, 2000.0f),
          HIKARI::Tip("吸う間に体が回る速さ（Gourd.absorbTurnSpeed）より速くしておくと、回り続けても脚が追いつく。"))
    FIELD(float, absorbStepMinSeconds, 0.27f, "一度踏み替え始めたら踏む長さ（秒）", HIKARI::Range(0.0f, 2.0f),
          HIKARI::Tip("足踏みのクリップの半周（片足を 1 回踏む）くらい。小さく回るたびに一瞬だけ足が浮かないように。"))
    FIELD(float, absorbTwistMax, 70.0f, "脚が残れる上限（度）", HIKARI::Range(0.0f, 120.0f),
          HIKARI::Tip("これを超えて回ると、脚は引きずられて付いて来る。"))
    FIELD(float, absorbStepMoveSpeed, 0.12f, "これより速く歩く間は足踏みにする（m/s）", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, absorbPullForward, 5.0f, "吸う力で胸を前へ引かれる角度（度。吸う速さが最大の時）",
          HIKARI::Range(0.0f, 30.0f),
          HIKARI::Tip("吸えている速さ（Gourd.intakeRate を absorbFullIntake で割った 0〜1）に比べて、胸（leanUpperNode）を"
                      "前へ倒す。霧が無くて吸えていない時は倒さない。"))
    FIELD(float, absorbStrainBack, 3.0f, "吸う力に腰の上を後ろへ反らして堪える角度（度）", HIKARI::Range(0.0f, 30.0f),
          HIKARI::Tip("吸えている速さに比べて、腰の上（leanLowerNode）を後ろへ反らす。"))
    FIELD(float, absorbShakeDegrees, 0.7f, "吸う力で震える大きさ（度）", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, absorbShakeHz, 13.0f, "震える速さ（Hz）", HIKARI::Range(1.0f, 40.0f))
    FIELD(float, absorbSlashPull, 7.0f, "斬撃を引き込む間に胸を前へ引かれる角度（度）", HIKARI::Range(0.0f, 30.0f),
          HIKARI::Tip("ボスの斬撃・ナイフを口へ引き込んでいる間（Gourd.pullBlend）に足す。腰の上の反らしも同じ割合で足す。"))
    FIELD(float, absorbSlashShake, 1.6f, "斬撃を引き込む間に震える大きさ（度）", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, absorbBiteKick, 9.0f, "斬撃を噛んだ時に胸を前へ弾く角度（度。いちばん倒れた所）",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, absorbGulpKick, 7.0f, "呑み込んだ時に胸を後ろへ弾く角度（度。いちばん反った所）",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, absorbKickHz, 5.0f, "弾いた後に戻る速さ（Hz）", HIKARI::Range(0.5f, 20.0f))

    // ---- ひょうたんを持つ（上半身に重ねる攻撃・吸い込みのクリップと、ひょうたんの置き場所）
    FIELD(float, attackCockTime, 0.387f, "攻撃：いちばん捻って引いた所（クリップの進み 0〜1）",
          HIKARI::Range(0.0f, 1.0f), HIKARI::Group("ひょうたんを持つ", false),
          HIKARI::Tip("攻撃のクリップは、抱えた構え → 右へ捻って引く → 前へ振り出す（撃つ）→ 構えへ戻る。"))
    FIELD(float, attackReleaseTime, 0.761f, "攻撃：振り出した所＝撃つ瞬間（クリップの進み 0〜1）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, attackCockShare, 0.4f, "攻撃：構えの前隙のうち、引くまでに使う割合", HIKARI::Range(0.05f, 0.95f),
          HIKARI::Tip(
              "前隙（砲撃の windupFrames）の初めのこの割合で引き、残りで振り出して、発射の tick に撃つ所へ届く。"))
    FIELD(
        float, attackStartTime, 0.13f, "攻撃：構えから引き始める所（クリップの進み 0〜1）", HIKARI::Range(0.0f, 0.5f),
        HIKARI::Tip("攻撃のクリップの初めは抱えたまま止まっている。1 発目の前隙はここから引く（短い前隙で引きが速くなり"
                    "すぎないように）。連射の振り直しも、構えへ戻り切った後にここから引く。"))
    FIELD(float, attackFollowPower, 4.0f, "攻撃：撃った後に構えへ戻る勢い", HIKARI::Range(1.0f, 10.0f),
          HIKARI::Tip(
              "撃った後、構えへ戻る動き（砲撃の recoveryFrames）を 1 − (1 − x)^この値 の形で流す。大きいほど撃った"
              "瞬間の勢いのまま速く戻り始め、早く構えに収まる。振り出しはこの戻り始めの速さで撃つ所へ届くよう"
              "加速の形を合わせる（撃つ瞬間に手が止まって見えない）。1 で戻りは同じ速さ（振り出しは止まって届く）。"))
    FIELD(int, chainSwingMinFrames, 18, "連射：振り直す最短の間隔 (F)", HIKARI::Range(1, 120),
          HIKARI::Tip("連射の間隔がこれより短い時は、振り直さずに撃つ所の前後で小さく突き出す。"))
    FIELD(float, chainPumpDepth, 0.08f, "連射：小さく突き出す深さ（クリップの進み）", HIKARI::Range(0.0f, 0.5f))
    FIELD(float, absorbLoopSeconds, 2.0f, "吸い込み：クリップを 1 周する時間（秒）", HIKARI::Range(0.1f, 20.0f))
    FIELD(float, holdLingerSeconds, 1.2f, "撃つ・吸うのを終えた後も抱えている時間（秒）", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Tip("この間は構えのまま両手の間に持ち、過ぎたら背中へ戻す。続けて撃つ時に背中から出し直さない。"))
    FIELD(float, layerBlendSeconds, 0.12f, "上半身の重ねを入れる・外す混ぜ（秒）", HIKARI::Range(0.0f, 1.0f))
    FIELD(
        float, layerCatchSeconds, 0.18f, "上半身の重ねを別のクリップへ替える時に、前の姿から寄せる長さ（秒）",
        HIKARI::Range(0.0f, 1.0f),
        HIKARI::Tip("吸う → 抱える・撃つ → 回復などで重ねのクリップを替える時、エンジンは前の重ねからは混ぜられない"
                    "（下の体の姿から混ぜ直すので手が一度下がる）。替えた瞬間の上半身の骨を前の姿のまま残し、この長さで"
                    "新しいクリップの姿へ寄せる。0 でこれまでどおり layerBlendSeconds で混ぜ直す。"))
    FIELD(float, healDrinkTime, 0.43f, "回復：飲む所（クリップの進み 0〜1）", HIKARI::Range(0.05f, 0.95f),
          HIKARI::Tip("頭をいちばん反らす所。Player の healApplyFrame（回復が起きる F）にここが来る速さで、初めから"
                      "終わりまで同じ速さで流す（回復が終わった後も、通常の状態のまま上半身だけ流し切る。回避・被弾・"
                      "撃つ・吸うで打ち切る）。"))
    FIELD(float, healGrabTime, 0.095f, "回復：右手が背中からひょうたんを取る所（クリップの進み 0〜1）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("ここで背中から右手へ持ち替える（前後 healCarryWidth の間で動かす）。"))
    FIELD(float, healReleaseTime, 0.70f, "回復：右手がひょうたんを背中へ戻す所（クリップの進み 0〜1）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, healCarryWidth, 0.012f, "回復：背中と手の持ち替えに使う幅（クリップの進み）",
          HIKARI::Range(0.0f, 0.3f),
          HIKARI::Tip("回復・収めるのクリップは、持ち替えの前後だけ右手を背中のひょうたんへ届かせてある（書き出しの "
                      "build_player_v2.py の REACH_WINDOWS。届いている間はおよそ 1 コマ）。この幅をそこに収めると、"
                      "ひょうたんは手と背中の間を飛ばない。"))
    FIELD(float, handShiftWidth, 0.03f, "回復・収める：右手だけと両手の間の持ち替えに使う幅（クリップの進み）",
          HIKARI::Range(0.0f, 0.3f),
          HIKARI::Tip(
              "healOneHandUntil・healOneHandFrom・sheatheOneHandFrom の所で、ひょうたんを右手と両手の間へ動かす幅。"))
    FIELD(float, healOneHandUntil, 0.16f, "回復：取ってから右手だけで持つ所まで（クリップの進み）",
          HIKARI::Range(0.0f, 1.0f), HIKARI::Tip("取ってから、左手が添えるまでは右手に置く。その後は両手の間。"))
    FIELD(float, healOneHandFrom, 0.62f, "回復：戻す前に右手だけで持つ所から（クリップの進み）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(HIKARI::Vec3, healHoldOffset, (HIKARI::Vec3{-0.12f, -0.02f, -0.08f}),
          "回復：両手の間から、ひょうたんの中心（m）",
          HIKARI::Tip(
              "体の向きで 左・上・前。飲む間は口を口元へ向けるので、前へ離すほど口が顔から離れ、上げるほど底が上がる。"
              "模型の大きさ（bodyScale）を変えるとひょうたんは大きくならないので、口と唇の間が変わる（c-23cc6a で "
              "1.45 倍に合わせて (-0.1, -0.02, -0.06) から口元へ 4 cm 寄せた）。"))
    FIELD(HIKARI::Vec3, healMouthOffset, (HIKARI::Vec3{0.0f, 0.07f, 0.09f}), "回復：頭の骨から口元（m）",
          HIKARI::Tip("体の向きで 左・上・前。飲む間、ひょうたんの口をここへ向ける。"))
    FIELD(float, showMouthSeconds, 1.2f, "演出で飲む時、ひょうたんの口を口元へ向ける・戻す時間（秒）",
          HIKARI::Range(0.0f, 3.0f),
          HIKARI::Tip(
              "締めの演出で両手で捧げ持った所から、両手の間に置いたまま、口だけを口元（healMouthOffset）へ少しずつ"
              "向ける（掲げて飲み始める前に向き終わる長さにする）。下ろす時も同じ長さで戻す。向け始める時刻は表 "
              "Data/Final/ending_tracks.csv の g_mode 5 の始まり。"))
    FIELD(float, showHandSeconds, 0.45f, "演出で持つ手を替える時間（秒）", HIKARI::Range(0.0f, 2.0f),
          HIKARI::Tip("締めの演出で、右手だけ・両手の間・左手だけの置き場所を替える時、この長さでなめらかに移す（短いと"
                      "手が離れている所で跳んで見える）。替える時刻は表 Data/Final/ending_tracks.csv の g_mode。"))
    FIELD(float, gourdCarrySeconds, 0.15f, "ひょうたんを背中と両手の間で持ち替える時間（秒）",
          HIKARI::Range(0.0f, 2.0f),
          HIKARI::Tip(
              "撃つ・吸うで背中から出す時。回復と収める動き（sheatheClip）の間は、クリップの手の動きで持ち替える。"))
    FIELD(float, sheatheReleaseTime, 0.5f, "収める：右手がひょうたんを背中へ掛ける所（クリップの進み 0〜1）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip(
              "撃つ・吸うのを終えて抱えている時間（holdLingerSeconds）が過ぎたら、収めるクリップを上半身に重ねる。"
              "ここで右手から背中へ持ち替える（前後 healCarryWidth の幅）。"))
    FIELD(float, sheatheOneHandFrom, 0.2f, "収める：右手だけで持つ所から（クリップの進み）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("それまでは両手の間、ここから右手に置いて背中へ運ぶ。"))
    FIELD(HIKARI::Vec3, gourdHoldOffset, (HIKARI::Vec3{0.0f, 0.02f, 0.1f}), "両手の間から、ひょうたんの中心（m）",
          HIKARI::Tip("胸の向きで 左・上・前（胸が捻れると一緒に回る）。両手の付け根の真ん中からずらす。"))
    FIELD(HIKARI::Vec3, gourdHandOffset, (HIKARI::Vec3{0.0f, 0.0f, 0.06f}), "右手だけで持つ時、右手から中心（m）",
          HIKARI::Tip("胸の向きで 左・上・前。回復で取ってから・戻す前と、収める動きで背中へ運ぶ間。"))
    FIELD(HIKARI::Vec3, gourdBackOffset, (HIKARI::Vec3{0.05f, -0.12f, -0.2f}),
          "背中の付け所から、ひょうたんの中心（m）",
          HIKARI::Tip("体の向きで 左・上・前（後ろは負）。背骨の付け所 Socket_Back からずらす。"))
    FIELD(HIKARI::Vec3, gourdBackAxis, (HIKARI::Vec3{-0.25f, 1.0f, -0.3f}), "背中のひょうたんの口の向き",
          HIKARI::Tip("体の向きで 左・上・前。長さは問わない。立った姿（待機の初め）での向きで、胴が傾く・回ると"
                      "（走りの前傾・回避の前転・吹っ飛び・倒れ）、背中の置き場所と一緒に胴に付いて回る。"))
    FIELD(HIKARI::Vec3, gourdHoldAxis, (HIKARI::Vec3{0.0f, 0.15f, 1.0f}), "抱えて休めている間のひょうたんの口の向き",
          HIKARI::Tip("体の向きで 左・上・前。長さは問わない。撃つ・吸う間は口を狙いへ向け、終えた後の抱えている間は"
                      "この向きへ戻す（体が狙いと違う方を向いても、ひょうたんが体と食い違わない）。"))
    FIELD(
        float, gourdAimSeconds, 0.1f, "ひょうたんの口を狙いへ向ける・戻す時間（秒）", HIKARI::Range(0.0f, 2.0f),
        HIKARI::Tip("撃つ・吸うのを始めた時に口を狙いへ回し、終えた時に抱えて休める向きへ戻す長さ。0 で一度に替わる。"))
    FIELD(float, gourdSwing, 1.0f, "背中と手の間を、胴の回りに回して運ぶ割合（0〜1）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("撃つ・吸うで背中から取る時、収めて背中へ戻す時の運び方。1 で胴の軸の回りを近い方へ回り込む"
                      "（胴を通り抜けない）。0 でまっすぐ運ぶ（前の動き）。"))
    FIELD(float, gourdAxisNearBack, 0.35f, "背中の近くで背中の向きへ寄せる距離（m、模型 1 倍で）",
          HIKARI::Range(0.0f, 2.0f),
          HIKARI::Tip("ひょうたんが背中の負い所からこの距離より近い間は、口の向きを抱える向きから背中に負う向きへ寄せる"
                      "（収める時に右手で背中へ運ぶ所で、前へ寝かせたまま胴を貫かないため）。0 で寄せない。"))
    FIELD(float, gourdBodyPush, 1.0f, "ひょうたんを胴・腿から押し出す割合（0〜1）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("撃つ・吸う・抱える・背中に負う間（回復で飲む間は除く）、ひょうたんの二つの膨らみ（球と見る）が"
                      "胴（腰から首の付け根までの楕円の柱）か腿に入り込んだら、その深さだけ外へ押し出す。両手で抱える"
                      "所は、模型の書き出し（build_player_v2.py の HOLD_CLEAR）で腕を前へ出してあるので、ここで押すのは"
                      "残りの数 cm（大きく押すと手から離れて見える）。0 で押し出さない。"))
    FIELD(float, gourdBodyHalfWidth, 0.17f, "押し出し：胴の横の半幅（m、模型 1 倍で）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("背骨の線から脇腹の表まで（太らせた模型 THICK_TORSO 1.15 で測った値）。模型の書き出しの "
                      "TORSO_W・TORSO_D・THIGH_R（腕を前へ出す計算）も同じ値にしておく。"))
    FIELD(float, gourdBodyHalfDepth, 0.12f, "押し出し：胴の前後の半幅（m、模型 1 倍で）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("背骨の線から胸・腹・背中の表まで。"))
    FIELD(float, gourdThighRadius, 0.1f, "押し出し：腿の太さ（半径 m、模型 1 倍で）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, gourdBodyClearance, 0.01f, "押し出し：体の表とのすき間（m、模型 1 倍で）", HIKARI::Range(0.0f, 0.3f))

    // ---- 設定（模型・クリップのつなぎ。ふつうは変えない）
    FIELD(HIKARI::Entity, bodyObject, {}, "見た目の模型の物体", HIKARI::Group("設定", false),
          HIKARI::Tip("模型と動画の部品を持つ、プレイヤーの子の物体。"))
    FIELD(std::string, idleClip, "Idle", "待機のクリップ")
    FIELD(std::string, moveClip, "Walk", "歩きのクリップ")
    FIELD(std::string, runClip, "Run", "走りのクリップ")
    FIELD(std::string, dodgeClip, "Dodge", "回避のクリップ")
    FIELD(std::string, walkBackClip, "WalkBack", "後ろ歩きのクリップ（空で使わない）",
          HIKARI::Tip("ロックオン中に後ろへ下がる時に流す（歩きを逆に流したもの）。"))
    FIELD(std::string, runBackClip, "RunBack", "後ろ走りのクリップ（空で使わない）",
          HIKARI::Tip("ロックオン中に後ろへ速く下がる時に流す（走りを逆に流したもの）。"))
    FIELD(std::string, stopClip, "RunStop", "走りから止まるクリップ（空で使わない）",
          HIKARI::Tip(
              "その場で腰が前へ流れ、膝で踏ん張って起き上がる。移動の入力を離して止まった時だけ流す（押したまま壁や"
              "ボスの体に当たって止まった時は流さない）。止まる途中で動き出すとすぐやめる。"))
    FIELD(float, stopClipSeconds, 1.125f, "走りから止まるクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(float, stopClipRootSeconds, 1.0f, "走りから止まるクリップの、根の動きが終わる所（秒）",
          HIKARI::Range(0.05f, 10.0f),
          HIKARI::Tip("Player の走りから止まる滑り（stopSlideDistance が 0 より大きい時）の長さ（stopSlideFrames）で、"
                      "ここまでが流れ切るよう再生の速さを合わせる（体が進む距離とクリップの足がそろう）。"))
    FIELD(std::string, rideClip, "Ride", "筋斗雲に乗っている間のクリップ",
          HIKARI::Tip("膝を曲げて腕で釣り合いを取る構え。模型に無い時は待機のクリップを流す。"))
    FIELD(float, dodgeClipSeconds, 2.7917f, "回避のクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f),
          HIKARI::Tip("ローリングの全体（Player の rollFrames）で流し切るよう、再生の速さをこの長さから決める。"))
    FIELD(std::string, staggerClip, "HitHeavy", "のけぞりのクリップ（空で使わない）",
          HIKARI::Tip(
              "大きく反って後ろへ押され、踏みとどまる（動捕。根の動き 0.87 m × 模型の大きさで、のけぞりの三歩の距離に"
              "近い）。のけぞりの全体（Player の staggerFrames）で流し切る。軽い方は HitLight（0.875 秒。根の"
              "動きは 0.17 m なので、のけぞりの三歩では足が滑る）。"))
    FIELD(float, staggerClipSeconds, 1.0f, "のけぞりのクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(std::string, flyClip, "HitFly", "吹っ飛ぶ宙のクリップ（空で使わない）",
          HIKARI::Tip("膝を抱え、体ごと後ろへ倒れて飛ぶ。地面に着くまで繰り返す。"))
    FIELD(std::string, downClip, "HitDown", "吹っ飛んで着地し、手を突くクリップ（空で使わない）",
          HIKARI::Tip("着地からダウンの終わり（Player の downFrames）までで流し切る。"))
    FIELD(float, downClipSeconds, 0.917f, "着地して手を突くクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(std::string, getUpClip, "HitGetUp", "起き上がりのクリップ（空で使わない）",
          HIKARI::Tip("起き上がり（Player の getUpFrames）で流し切る。"))
    FIELD(float, getUpClipSeconds, 0.75f, "起き上がりのクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(std::string, deadClip, "HitDead", "死んだ時のクリップ（空で使わない）",
          HIKARI::Tip("手を上げ、膝を突いて両手を突き、うつ伏せに倒れて止まる（動捕。3.9 秒）。"))
    FIELD(std::string, attackClip, "Attack", "攻撃のクリップ（上半身に重ねる）")
    FIELD(std::string, absorbClip, "Absorb", "吸い込みのクリップ（上半身に重ねる）",
          HIKARI::Tip("筋斗雲に乗ったまま吸う間と、模型に踏ん張る構えのクリップが無い時に使う。地上では absorbBraceClip。"))
    FIELD(std::string, absorbBraceClip, "AbsorbBrace", "地上で吸う：踏ん張る構えのクリップ（全身。空で使わない）",
          HIKARI::Tip("足を前後に開いて腰を落とし、上体を後ろへ傾けてひょうたんを両手で前へ構える（繰り返す。2 秒）。"
                      "下の体に流し、上半身にも重ねる（上半身の向きはクリップのまま）。"))
    FIELD(std::string, absorbStepClip, "AbsorbStep", "地上で吸う：構えのまま足を踏み替えるクリップ（空で使わない）",
          HIKARI::Tip("構えのまま左右の足を交互に浮かせる（繰り返す。0.54 秒）。向きを追う間と歩く間に下の体に流す。"))
    FIELD(std::string, absorbDrawClip, "AbsorbDraw", "地上で吸う：背中から取り出すクリップ（上半身に重ねる。空で使わない）",
          HIKARI::Tip("右手で背中のひょうたんを取り、両手で構えへ持ってくる（回復の初めを縮めたもの。終わりは構えの "
                      "初めの姿）。"))
    FIELD(std::string, healClip, "Heal", "回復のクリップ（上半身に重ねる。空で使わない）",
          HIKARI::Tip("右手で背中のひょうたんを取り、両手で口の前へ持ち上げ、頭を反らして飲み、下ろして背中へ戻す"
                      "（動捕。3.5 秒）。速さは healDrinkTime を回復が起きる F に合わせて決める。"))
    FIELD(std::string, sheatheClip, "Sheathe", "収めるクリップ（上半身に重ねる。空で使わない）",
          HIKARI::Tip("抱えたひょうたんを右手で背中へ掛け、手を下ろす（動捕）。撃つ・吸うのを終えて抱えている時間が"
                      "過ぎたら流す。"))
    FIELD(float, sheatheClipSeconds, 2.042f, "収めるクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(std::string, pourClip, "Show_Summon", "演出：ひょうたんから雲を注ぐクリップ（空で使わない）",
          HIKARI::Tip("第 3 段階の入りで、右手で背中のひょうたんを取り、しゃがんで口を地面へ向け、雲を注ぎ出して跳び乗る"
                      "（動捕。7.1 秒）。このクリップの間は、下の 2 つの所で、ひょうたんを背中と右手の間で持ち替える。"))
    FIELD(float, pourGrabTime, 0.531f, "演出の注ぐ：右手が背中のひょうたんを取る所（クリップの進み 0〜1）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("クリップは 3.70〜4.10 秒で右手が背中のひょうたんに届いている。持ち替え（ここから pourCarryWidth）を"
                      "その間に収める。"))
    FIELD(float, pourStowTime, 0.821f, "演出の注ぐ：ひょうたんを背中へ戻す所（クリップの進み 0〜1）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, pourCarryWidth, 0.03f, "演出の注ぐ：持ち替えに使う幅（クリップの進み）", HIKARI::Range(0.0f, 0.5f))
    FIELD(float, attackClipSeconds, 2.583f, "攻撃のクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f),
          HIKARI::Tip("重ねのクリップを替える時に、新しいクリップの姿を取り出すのに使う（layerCatchSeconds）。"))
    FIELD(float, absorbClipSeconds, 1.958f, "吸い込みのクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(float, absorbBraceClipSeconds, 2.0f, "踏ん張る構えのクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(float, absorbDrawClipSeconds, 0.333f, "取り出すクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(float, healClipSeconds, 3.5f, "回復のクリップの長さ（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(std::string, headNode, "Head", "頭の骨（回復で、ひょうたんの口を向ける所）")
    FIELD(std::string, upperBodyNode, "Spine", "上半身の重ねの根の骨", HIKARI::Tip("この骨から先だけに重ねる。"))
    FIELD(std::string, leanLowerNode, "Spine1", "傾きを受け持つ下の骨")
    FIELD(std::string, leanUpperNode, "Spine2", "傾きを受け持つ上の骨")
    FIELD(std::string, strideNode, "Hips", "ロックオン中の足運びで、進む向きへひねる腰の骨",
          HIKARI::Tip("上半身は upperBodyNode・leanLowerNode・leanUpperNode の 3 本で同じだけ戻す。"))
    FIELD(std::string, cinematicNode, "Hips", "演出のクリップを重ねる根の骨（全身に重ねる）",
          HIKARI::Tip("演出（第 3 段階の入りなど）が頼んだクリップは、この骨から先へ重ねる。"))
    FIELD(std::string, handLeftSocket, "Socket_Hand_L", "左手の付け所")
    FIELD(std::string, handRightSocket, "Socket_Hand_R", "右手の付け所")
    FIELD(std::string, backSocket, "Socket_Back", "背中の付け所")

    // ---- 内部（ふつうは触らない）
    FIELD(float, playRateMin, 0.65f, "再生の速さの下限（倍）", HIKARI::Range(0.05f, 4.0f),
          HIKARI::Group("内部（ふつうは触らない）", false))
    FIELD(float, playRateMax, 1.5f, "再生の速さの上限（倍）", HIKARI::Range(0.05f, 4.0f))
    FIELD(float, speedSmoothSeconds, 0.08f, "速さをならす長さ（秒）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, accelSmoothSeconds, 0.12f, "加速をならす長さ（秒）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, teleportDistance, 3.0f, "瞬間移動とみなす距離（m）", HIKARI::Range(0.1f, 100.0f),
          HIKARI::Tip("1 フレームでこれより動いたら、ばねと速さを戻す。"))
    FIELD(float, chestShare, 0.4f, "傾きの上の骨の割合", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("残りは下の骨が受け持つ。"))
    FIELD(int, traceEveryFrames, 0, "記録の間隔（フレーム）", HIKARI::Range(0, 600),
          HIKARI::Tip(
              "確かめ用。0 で出さない。10 にすると、クリップ・傾き・上半身の重ね・ひょうたんの持ち方を記録に出す。"))

    // 実行時（保存しない）。
    bool started = false;
    std::string playing;
    float playRate = 1.0f;
    int band = 0; // 0 待機・1 歩き・2 走り・3 筋斗雲に乗る
    // 状態に合わせて流している動き（PlayerLook.cpp の LookPose）と再生の速さ、その状態の経過（F。減ったら同じ状態に入り直した）。
    int pose = 0;
    float poseRate = 1.0f;
    int poseFrame = 0;
    // 走りから止まる：続けて走っている長さ（秒）、最後に走っていた時からの秒、止まるクリップの残り（秒。0 は流していない）。
    float runHeld = 0.0f;
    float sinceRun = 1000.0f;
    float stopLeft = 0.0f;
    // 回避の終わりの立ち上がりを流している残り（秒。0 は流していない）。
    float dodgeLeft = 0.0f;
    // ロックオン中の足運び：後ろ歩きにしているか、腰のひねり（度。左が正）。
    bool backward = false;
    float twist = 0.0f;
    bool twistApplied = false;
    // 向きの跳び：前のフレームの体の向き（度）、模型を前の向きに残している角度（度。左が正）とその速さ（度/秒）、
    // 模型の物体にいま掛けている角度、いまの跳びを追いつかせる長さ（秒。跳んだ時の状態で決める）。
    bool turnKnown = false;
    float turnYaw = 0.0f;
    float turnLag = 0.0f;
    float turnLagSpeed = 0.0f;
    float turnApplied = 0.0f;
    float turnCatchNow = 0.16f;
    // 重ねのクリップを替えた時に、上半身の骨（PlayerLook.cpp の kCatchNames の Hips より先）に残す
    // 前の姿との差（骨の局所の回り）、寄せ終わるまでの残り（秒）、骨に掛けているか。
    // このフレームの傾き・ひねりの足し分（背骨 3 本。重ねて掛け直す）。
    std::array<HIKARI::GameProjectQuaternion, 13> catchRotation{};
    float catchLeft = 0.0f;
    bool catchApplied = false;
    HIKARI::GameProjectQuaternion swaySpine{0.0f, 0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectQuaternion swayLower{0.0f, 0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectQuaternion swayUpper{0.0f, 0.0f, 0.0f, 1.0f};
    // ならす前の水平の速さ（m/s。止まったかを見る）。
    float rawSpeed = 0.0f;
    // ひょうたんが胴・腿に入り込んでいた深さと、外へ押し出した長さ（m。確かめの記録）。
    float gourdDepth = 0.0f;
    float gourdPushed = 0.0f;
    int gourdSwingSign = 0; // 胴の回りに回す向き（運び始めに決める。0＝まだ）
    bool hasLast = false;
    HIKARI::GameProjectFloat3 lastPosition{};
    HIKARI::GameProjectFloat3 velocity{};
    HIKARI::GameProjectFloat3 lastVelocity{};
    HIKARI::GameProjectFloat3 accel{};
    PlayerLookSpring lean{}, bank{};
    int traceCounter = 0;
    std::string failedClip;
    // 演出のクリップ（演出が毎フレーム頼む。PlayerLookCinematic）：流すクリップ（空は頼んでいない）、その時刻（0〜1）、
    // 外す時にふだんの姿へ混ぜる長さ (秒)。いま重ねているクリップ（空は重ねていない）と、模型に無かったクリップ。
    std::string cinematicClip;
    bool cinematicAim = false; // 演出：手に持っている間、ひょうたんの口を狙い（Gourd の狙いの上書き）へ向ける
    float cinematicNormalized = 0.0f;
    float cinematicBlendOut = 0.3f;
    std::string cinematicLayered;
    std::string cinematicFailed;
    // 上半身の重ね：いま重ねているクリップ（空は重ねていない）と進み、抱えている残り（秒）、吸い込みの経過（秒）。
    std::string layerClip;
    float layerTime = 0.0f;
    float holdLeft = 0.0f;
    float absorbClock = 0.0f;
    // ひょうたんを両手の間に持っている度合い（0 背中・1 両手）。回復で持った時は、背中へ戻すまで drinking を立てる。
    float carry = 0.0f;
    bool drinking = false;
    bool carryPlaced = false;
    // 上半身の重ねが決める、ひょうたんの持ち方：持ち替えの度合いをクリップの進みで決めるか（carryDriven）とその値、
    // 右手だけに置く度合い（0 両手の間・1 右手）。
    bool carryDriven = false;
    float carryTarget = 0.0f;
    float rightHand = 0.0f;
    // 回復の上半身の時計：回復を始めてからの F（補間の端数を含む。回復の状態を出た後も流し切る間は数え続ける。負は流して
    // いない）、前のフレームに回復のクリップを流していたか、始めた時にもう手に持っていたか。
    // 収める動きの経過（秒。負は流していない）と、前のフレームに抱えていたか（抱えるのが終わった時に収め始める）。
    float healElapsed = -1.0f;
    bool healActive = false;
    bool healStartHeld = false;
    float sheatheClock = -1.0f;
    bool wasHolding = false;
    // 走りから止まるクリップを、規則の滑りに合わせて流しているか（滑りの始まりを一度だけ拾う）と、その再生の速さ。
    bool stopFromSlide = false;
    bool slideSeen = false;
    float stopRate = 1.0f;
    // 撃つ・吸う間か（上半身の重ねが決める）と、ひょうたんの口を狙いへ向けている度合い（0 体の持つ向き・1 狙い）。
    bool aiming = false;
    float aim = 0.0f;
    // 背中の付け所の、立った姿（待機のクリップの初め）での向き（模型の空間）。取れたか、取った時の待機のクリップ、
    // 取れない時に試し直す残りの回数。
    HIKARI::GameProjectQuaternion backRest{0.0f, 0.0f, 0.0f, 1.0f};
    bool backRestKnown = false;
    std::string backRestClip;
    int backRestTries = 0;
    // 演出が描画のフレームごとに決める根の姿（第 3 段階の締めの演出）：showRootFrame が今の描画のフレームの番号の間は、
    // 模型の物体を、プレイヤーの物体が showRoot（体の中心と向き。傾きを含む）にあるものとして置く。速く動く舞台の上では、
    // 固定 tick の体は少し遅れて付いて来るだけなので、描画の時刻の姿をそのまま使わないとがたつく。外れたら、置き始めた
    // 時の模型の局所の姿（showRootSavedLocal）へ戻す。
    uint64_t showRootFrame = ~0ull;
    HIKARI::GameProjectTransform showRoot{};
    bool showRootApplied = false;
    HIKARI::GameProjectTransform showRootSavedLocal{};
    // 演出がひょうたんを手に持たせる（showHoldFrame が今の描画のフレームの番号の間）：1 右手・2 両手・3 左手・
    // 4 両手で口を口元へ向ける（飲む）。
    uint64_t showHoldFrame = ~0ull;
    int showHold = 0;
    // ひょうたんを左手だけに置く度合い（0 右手か両手の間・1 左手）。
    float leftHand = 0.0f;
    // 演出で飲む間、ひょうたんの口を口元へ向ける度合い（0 抱える向き・1 口元）。
    float showMouth = 0.0f;
    // 地上で吸う間の踏ん張り：下の体を構え・足踏みにしているか、脚の向き（世界の度）を追っているかとその向き、
    // 踏み替えているかとその経過（秒）。
    bool stanceOn = false;
    bool stanceLegs = false;
    float legYaw = 0.0f;
    bool stepping = false;
    float stepTime = 0.0f;
    // 取り出す動きの経過（秒。負は流していない）と、構えを流し始めた時の吸い込みの経過（秒）。
    float drawClock = -1.0f;
    float braceStart = 0.0f;
    // 吸う力の手応え：吸えている速さ・斬撃を引き込む度合い（0〜1、ならした値）、震えの時計（秒）、弾くばね、
    // 見た噛んだ数・呑み込んだ数（増えたら弾く）、このフレームに背骨へ足す角度（度。下の骨の前後・上の骨の前後と左右）。
    float absorbPull = 0.0f;
    float absorbSlash = 0.0f;
    float shakeClock = 0.0f;
    PlayerLookSpring absorbKick{};
    bool absorbSeen = false;
    uint64_t biteSeen = 0;
    uint64_t gulpSeen = 0;
    float absorbLowerPitch = 0.0f;
    float absorbUpperPitch = 0.0f;
    float absorbUpperRoll = 0.0f;
};

// 演出が手に持たせるひょうたんの持ち方（PlayerLook::showHold）。
inline constexpr int kPlayerShowHoldRight = 1;
inline constexpr int kPlayerShowHoldBoth = 2;
inline constexpr int kPlayerShowHoldLeft = 3;
inline constexpr int kPlayerShowHoldDrink = 4;

namespace PlayerLookSystem {
// 描画のフレームごと（姿の補間の後、骨の動画の評価の前）。alpha は固定 tick の補間の割合（撃つ動きの時計に使う）。
void LateUpdate(HIKARI::WorldView& world, float alpha, float dt);
} // namespace PlayerLookSystem

} // namespace Project_TD2_2
