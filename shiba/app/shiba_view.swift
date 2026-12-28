import SwiftUI
import UIKit
import Combine

struct ShibaPetView: View {
    @State private var phase: ShibaPhase = .idle
    @State private var petFrames: [UIImage] = []
    @State private var frameIndex: Int = 0
    @State private var logTail: String = ""

    private let frameTimer = Timer.publish(every: 0.125, on: .main, in: .common).autoconnect()
    private let logTimer = Timer.publish(every: 1.0, on: .main, in: .common).autoconnect()

    private var title: String {
        switch phase {
        case .idle: return "把柴犬放到桌面"
        case .kaslr: return "正在绕过 KASLR…"
        case .exploit: return "正在取得内核读写…"
        case .findSpringBoard: return "正在连接 SpringBoard…"
        case .remoteCall1: return "正在贴柴犬… (1/3)"
        case .remoteCall2: return "正在贴柴犬… (2/3)"
        case .remoteCall3: return "正在贴柴犬… (3/3)"
        case .done: return "放生成功！"
        case .failed: return "失败 —— 重启后重试"
        }
    }

    private var subtitle: String {
        switch phase {
        case .done: return "柴犬已经在桌面上自己溜达了，回主屏幕看看它。"
        case .failed: return "如果反复失败，先重启；日志在 Documents/ShibaPet.log。"
        default: return "Terminus 内核通道 + SpringBoard RemoteCall，一次性安装，退出应用后继续活动。"
        }
    }

    private var isEnabled: Bool {
        phase == .idle || phase == .done || phase == .failed
    }

    private var isBusy: Bool {
        !isEnabled
    }

    var body: some View {
        ScrollView {
            VStack(spacing: 18) {
                petStage
                header
                runButton
                interactions
                supportCard
                if !logTail.isEmpty {
                    logCard
                }
            }
            .padding(.horizontal, 20)
            .padding(.vertical, 16)
        }
        .scrollIndicators(.hidden)
        .navigationTitle("柴犬桌宠")
        .navigationBarTitleDisplayMode(.inline)
        .onAppear {
            loadPetFrames()
            logTail = ShibaPetLogTail(10)
            if CommandLine.arguments.contains("--auto-run") {
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) {
                    run()
                }
            }
        }
        .onReceive(frameTimer) { _ in
            guard !petFrames.isEmpty else { return }
            frameIndex = (frameIndex + 1) % petFrames.count
        }
        .onReceive(logTimer) { _ in
            if !isEnabled {
                logTail = ShibaPetLogTail(14)
            }
        }
    }

    // MARK: - Pieces

    private var petStage: some View {
        ZStack {
            RoundedRectangle(cornerRadius: 34, style: .continuous)
                .fill(
                    LinearGradient(
                        colors: [Color(red: 1.0, green: 0.94, blue: 0.82),
                                 Color(red: 1.0, green: 0.86, blue: 0.66)],
                        startPoint: .top,
                        endPoint: .bottom
                    )
                )
            Circle()
                .fill(Color.white.opacity(0.45))
                .frame(width: 190, height: 190)
            if petFrames.isEmpty {
                Text("🐕")
                    .font(.system(size: 84))
            } else {
                Image(uiImage: petFrames[frameIndex])
                    .resizable()
                    .interpolation(.high)
                    .scaledToFit()
                    .frame(width: 190, height: 190)
                    .accessibilityLabel("柴犬")
            }
        }
        .frame(height: 232)
        .overlay(alignment: .bottom) {
            Text("赤柴 · 卡通柴柴")
                .font(.footnote.weight(.semibold))
                .foregroundStyle(.brown.opacity(0.75))
                .padding(.bottom, 10)
        }
    }

    private var header: some View {
        VStack(spacing: 6) {
            Text("柴犬桌宠")
                .font(.title2.weight(.heavy))
            Text(subtitle)
                .font(.footnote)
                .foregroundStyle(.secondary)
                .multilineTextAlignment(.center)
        }
    }

    private var runButton: some View {
        Button(action: run) {
            HStack(spacing: 10) {
                if isBusy {
                    ProgressView().tint(.white)
                }
                Text(title)
                    .font(.headline.weight(.bold))
            }
            .frame(maxWidth: .infinity)
            .padding(.vertical, 15)
            .foregroundStyle(.white)
            .background(
                RoundedRectangle(cornerRadius: 18, style: .continuous)
                    .fill(isEnabled
                          ? LinearGradient(colors: [Color(red: 0.95, green: 0.58, blue: 0.20),
                                                    Color(red: 0.88, green: 0.44, blue: 0.12)],
                                           startPoint: .top, endPoint: .bottom)
                          : LinearGradient(colors: [Color.gray.opacity(0.55),
                                                    Color.gray.opacity(0.45)],
                                           startPoint: .top, endPoint: .bottom))
            )
            .shadow(color: .orange.opacity(isEnabled ? 0.30 : 0), radius: 12, y: 6)
        }
        .buttonStyle(.plain)
        .disabled(!isEnabled)
        .padding(.top, 2)
    }

    private var interactions: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("怎么跟它玩")
                .font(.subheadline.weight(.bold))
            LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 8) {
                cheat("👆", "点一下", "摸头 · 爱心")
                cheat("👆👆", "双击", "汪汪叫")
                cheat("✊", "长按", "打盹 Zzz")
                cheat("⬆️", "上滑", "蹦起来")
                cheat("⬅️➡️", "左右滑", "撒腿小跑")
                cheat("✌️", "双指轻点", "转圈圈")
            }
        }
        .padding(14)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous)
            .fill(Color(.secondarySystemBackground)))
    }

    private func cheat(_ symbol: String, _ name: String, _ effect: String) -> some View {
        HStack(spacing: 8) {
            Text(symbol).font(.title3)
            VStack(alignment: .leading, spacing: 1) {
                Text(name).font(.footnote.weight(.semibold))
                Text(effect).font(.caption2).foregroundStyle(.secondary)
            }
            Spacer(minLength: 0)
        }
        .padding(.vertical, 6)
        .padding(.horizontal, 8)
        .background(RoundedRectangle(cornerRadius: 12, style: .continuous)
            .fill(Color(.systemBackground)))
    }

    private var supportCard: some View {
        VStack(alignment: .leading, spacing: 6) {
            Label("支持范围", systemImage: "checkmark.shield")
                .font(.subheadline.weight(.bold))
            Text("仅 iPhone 18 Pro (iPhone19,2) · iOS 27.0.1 (24A446) 与 iPhone Duo (iPhone19,4) · iOS 27.1 (24A94425)，其它机型/版本直接拒绝运行。")
                .font(.caption)
                .foregroundStyle(.secondary)
            Text("内置 kernelcache.iPhone19,2-24A446，无需联网下载内核缓存。")
                .font(.caption)
                .foregroundStyle(.secondary)
            Text("再点一次按钮会先收起桌面上的旧柴犬，再重新放一只。")
                .font(.caption)
                .foregroundStyle(.secondary)
        }
        .padding(14)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous)
            .fill(Color(.secondarySystemBackground)))
    }

    private var logCard: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("最近日志")
                .font(.caption.weight(.bold))
            Text(logTail)
                .font(.system(size: 10, design: .monospaced))
                .foregroundStyle(.secondary)
                .lineLimit(10)
                .frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(12)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous)
            .fill(Color(.tertiarySystemBackground)))
    }

    // MARK: - Actions

    private func loadPetFrames() {
        guard petFrames.isEmpty else { return }
        var images: [UIImage] = []
        for index in 0..<8 {
            let name = String(format: "pet_%02d", index)
            if let path = Bundle.main.path(forResource: name, ofType: "png",
                                           inDirectory: "shiba-sprites"),
               let image = UIImage(contentsOfFile: path) {
                images.append(image)
            }
        }
        petFrames = images
    }

    private func run() {
        guard isEnabled else { return }
        phase = .kaslr
        UIApplication.shared.isIdleTimerDisabled = true
        ShibaPetRun { newPhase in
            DispatchQueue.main.async {
                phase = newPhase
                logTail = ShibaPetLogTail(10)
                if newPhase == .failed {
                    UIApplication.shared.isIdleTimerDisabled = false
                } else if newPhase == .done {
                    // Drop to the Home Screen so the SpringBoard pet is what
                    // remains on screen, then exit the app.
                    DispatchQueue.main.asyncAfter(deadline: .now() + 1.0) {
                        UIApplication.shared.perform(NSSelectorFromString("suspend"))
                        DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) {
                            exit(0)
                        }
                    }
                }
            }
        }
    }
}
