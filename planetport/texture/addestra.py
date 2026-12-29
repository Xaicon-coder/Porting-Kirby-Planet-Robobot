"""Insegna alla rete a ridare le lettere di disegna.py dopo averle ridotte a un quarto e a 16 livelli, come sul 3DS.

  python addestra.py <minuti> <processori> <cartella>

Prima vanno disegnate quattro serie da 900, con i semi da 1 a 4. Serve PyTorch; bastano 9 minuti di processore.
"""

import sys, time, numpy as np, torch, torch.nn as nn, torch.nn.functional as Fn

C = 16


class Net(nn.Module):
    def __init__(s):
        super().__init__()
        k = dict(padding_mode='replicate')
        s.c = nn.ModuleList(
            [
                nn.Conv2d(1, C, 5, padding=2, **k),
                nn.Conv2d(C, C, 3, padding=1, **k),
                nn.Conv2d(C, C, 3, padding=1, **k),
                nn.Conv2d(C, 16, 3, padding=1, **k),
            ]
        )
        nn.init.zeros_(s.c[-1].weight)
        nn.init.zeros_(s.c[-1].bias)

    def forward(s, x):
        h = x - 0.5
        for l in s.c[:-1]:
            h = Fn.leaky_relu(l(h), 0.125)
        P = Fn.pad(x, (1, 1, 1, 1), mode='replicate')
        u = Fn.interpolate(P, scale_factor=4, mode='bilinear', align_corners=False)[..., 4:-4, 4:-4]
        return u + Fn.pixel_shuffle(s.c[-1](h), 4)


def batch(D, n, L=40):
    i = torch.randint(len(D), (n,))
    P = L * 4
    ox = 4 * torch.randint((256 - P) // 4 + 1, (1,)).item()
    oy = 4 * torch.randint((256 - P) // 4 + 1, (1,)).item()
    y = D[i, :, oy : oy + P, ox : ox + P].float() / 255
    k = torch.randint(8, (1,)).item()
    y = torch.rot90(y, k % 4, (2, 3))
    y = y.flip(3) if k > 3 else y
    x = Fn.avg_pool2d(y, 4)
    j = n // 6
    x[:j] = Fn.avg_pool2d(y[:j, :, 1::2, 1::2], 2)  # (alcune con bordi meno sfumati)
    x[n // 8 :] = torch.round(x[n // 8 :] * 15) / 15
    return x, y


if __name__ == '__main__':
    mins, DIR = float(sys.argv[1]), sys.argv[3]
    torch.set_num_threads(int(sys.argv[2]))
    torch.manual_seed(1)
    D = torch.from_numpy(np.concatenate([np.load(f'{DIR}/letters_{s}.npy') for s in (1, 2, 3, 4)])).permute(
        0, 3, 1, 2
    )
    V = D[-64:]
    T = D[:-64]
    net = Net()
    opt = torch.optim.Adam(net.parameters(), 3e-3)
    vx, vy = batch(V, 64)
    t0 = time.time()
    it = 0
    while (f := (time.time() - t0) / (mins * 60)) < 1:
        for g in opt.param_groups:
            g['lr'] = 3e-3 * (0.5 + 0.5 * np.cos(np.pi * f)) + 2e-5
        x, y = batch(T, 16)
        o = net(x)
        d = o - y
        l = torch.sqrt(d * d + 1e-5).mean()
        gx = (o[..., 1:] - o[..., :-1]) - (y[..., 1:] - y[..., :-1])
        gy = (o[..., 1:, :] - o[..., :-1, :]) - (y[..., 1:, :] - y[..., :-1, :])
        l = l + 0.5 * (gx.abs().mean() + gy.abs().mean())
        opt.zero_grad()
        l.backward()
        nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        it += 1
        if it % 500 == 0:
            with torch.no_grad():
                e = ((net(vx).clamp(0, 1) - vy) ** 2).mean().sqrt().item()
            print(it, round(time.time() - t0), 'errore %.4f' % e, flush=True)
    torch.save(net.state_dict(), f'{DIR}/letters.pt')
