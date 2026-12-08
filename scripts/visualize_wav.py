import os
import sys
import wave
import argparse
import numpy as np
import matplotlib.pyplot as plt
from matplotlib.gridspec import GridSpec


def load_wav(path):
    """Загружает WAV-файл через стандартный модуль wave."""
    with wave.open(path, 'rb') as wf:
        n_channels = wf.getnchannels()
        sampwidth = wf.getsampwidth()
        framerate = wf.getframerate()
        n_frames = wf.getnframes()
        raw = wf.readframes(n_frames)

    if sampwidth == 1:
        dtype = np.uint8
    elif sampwidth == 2:
        dtype = np.int16
    elif sampwidth == 3:
        a = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        data = (a[:, 0].astype(np.int32) |
                (a[:, 1].astype(np.int32) << 8) |
                (a[:, 2].astype(np.int32) << 16))
        data = np.where(data & 0x800000, data - 0x1000000, data)
        samples = data.astype(np.float32) / 2**23
        if n_channels > 1:
            samples = samples.reshape(-1, n_channels)
        return samples, framerate
    elif sampwidth == 4:
        dtype = np.int32
    else:
        raise ValueError(f"Неподдерживаемая ширина сэмпла: {sampwidth}")

    data = np.frombuffer(raw, dtype=dtype).astype(np.float32)

    if dtype == np.uint8:
        data = (data - 128.0) / 128.0
    else:
        data = data / np.iinfo(dtype).max

    if n_channels > 1:
        data = data.reshape(-1, n_channels)

    return data, framerate


def find_wav_files(folder):
    """Возвращает отсортированный список .wav файлов в папке (без рекурсии)."""
    if not os.path.isdir(folder):
        raise NotADirectoryError(f"Папка не найдена: {folder}")
    files = [
        os.path.join(folder, f)
        for f in sorted(os.listdir(folder))
        if f.lower().endswith(".wav") and os.path.isfile(os.path.join(folder, f))
    ]
    return files

def plot_wavs(paths, max_seconds=10.0, save_path=None):
    """Строит waveform + спектрограмму для каждого файла."""
    n = len(paths)
    fig = plt.figure(figsize=(14, 3.2 * n))
    gs = GridSpec(n, 2, figure=fig, width_ratios=[3, 2])

    for i, path in enumerate(paths):
        try:
            samples, sr = load_wav(path)
        except Exception as e:
            print(f"[!] Не удалось загрузить {path}: {e}")
            continue

        mono = samples.mean(axis=1) if samples.ndim > 1 else samples

        max_samples = int(sr * max_seconds)
        mono_plot = mono[:max_samples]
        t = np.arange(len(mono_plot)) / sr

        name = os.path.basename(path)
        duration = len(mono) / sr
        n_ch = samples.shape[1] if samples.ndim > 1 else 1

        # --- Waveform ---
        ax_wave = fig.add_subplot(gs[i, 0])
        ax_wave.plot(t, mono_plot, linewidth=0.6, color='#1f77b4')
        ax_wave.set_title(
            f"{name}  (sr={sr} Hz, dur={duration:.2f}s, ch={n_ch})",
            fontsize=10,
        )
        ax_wave.set_ylabel("Амплитуда")
        ax_wave.set_xlabel("Время, с")
        ax_wave.grid(True, alpha=0.3)
        ax_wave.set_xlim(0, t[-1] if len(t) else 1)

        # --- Спектрограмма ---
        ax_spec = fig.add_subplot(gs[i, 1])
        if len(mono_plot) > 256:
            ax_spec.specgram(mono_plot, NFFT=1024, Fs=sr,
                             noverlap=768, cmap='magma')
            ax_spec.set_ylabel("Частота, Гц")
            ax_spec.set_xlabel("Время, с")
            ax_spec.set_ylim(0, sr / 2)
        else:
            ax_spec.text(0.5, 0.5, "Слишком короткий сигнал",
                         ha='center', va='center', transform=ax_spec.transAxes)
        ax_spec.set_title("Спектрограмма", fontsize=10)

    plt.tight_layout()

    if save_path:
        plt.savefig(save_path, dpi=120, bbox_inches='tight')
        print(f"Сохранено: {save_path}")
    else:
        plt.show()


def main():
    parser = argparse.ArgumentParser(
        description="Визуализация всех .wav файлов из папки."
    )
    parser.add_argument(
        "folder",
        nargs="?",
        default=".",
        help="Путь к папке с .wav файлами (по умолчанию: текущая папка)",
    )
    parser.add_argument(
        "--max-seconds",
        type=float,
        default=10.0,
        help="Максимум секунд для отображения (по умолчанию: 10)",
    )
    parser.add_argument(
        "--save",
        metavar="FILE",
        help="Сохранить результат в файл (например, out.png) вместо показа",
    )
    args = parser.parse_args()

    try:
        files = find_wav_files(args.folder)
    except NotADirectoryError as e:
        print(f"[!] {e}")
        sys.exit(1)

    if not files:
        print(f"[!] В папке '{args.folder}' не найдено .wav файлов.")
        sys.exit(1)

    print(f"Найдено файлов: {len(files)}")
    for f in files:
        print(f"  - {os.path.basename(f)}")

    plot_wavs(files, max_seconds=args.max_seconds, save_path=args.save)


if __name__ == "__main__":
    main()