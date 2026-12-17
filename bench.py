import signal
import subprocess
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


MESSAGES = 10_000
REPEATS = 3
SIZES = (16, 64, 256, 512, 1024)
CLIENTS = (2, 4, 8, 16, 32)


def start_client(login):
    return subprocess.Popen(
        ["./build/client", "--login", login],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        text=True,
    )


def expect(client, prefix):
    line = client.stdout.readline().rstrip("\n")

    if not line.startswith(prefix):
        raise RuntimeError(f"Expected {prefix!r}, got {line!r}")


def exchange(sender, receiver, sender_login, receiver_login, size, count):
    text = "x" * size
    command = f"/send {receiver_login} {text}\n"
    expected = f"[{sender_login}] {text}"
    total_latency = 0.0

    for _ in range(count):
        start = time.perf_counter()

        sender.stdin.write(command)
        sender.stdin.flush()
        expect(sender, "[accepted]")
        expect(receiver, expected)

        total_latency += time.perf_counter() - start

    return total_latency


def run(clients, size):
    processes = []
    pool = ThreadPoolExecutor(max_workers=clients // 2)

    try:
        signal.alarm(120)
        server = subprocess.Popen(["./build/server"])
        processes.append(server)
        time.sleep(0.3)

        if server.poll() is not None:
            raise RuntimeError("Server failed to start")

        for i in range(1, clients + 1):
            login = f"user{i}"
            client = start_client(login)
            processes.append(client)
            expect(client, f"Connected as '{login}'")

        pairs = clients // 2
        start = time.perf_counter()
        jobs = []

        for i in range(pairs):
            a = 2 * i + 1
            b = a + 1
            count = MESSAGES // pairs + (i < MESSAGES % pairs)

            jobs.append(pool.submit(
                exchange, processes[a], processes[b],
                f"user{a}", f"user{b}", size, count,
            ))

        latency = sum(job.result() for job in jobs)
        elapsed = time.perf_counter() - start

        return elapsed, MESSAGES / elapsed, latency * 1000 / MESSAGES

    finally:
        signal.alarm(0)

        for process in reversed(processes):
            if process.poll() is None:
                process.terminate()

            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()

        pool.shutdown()


def timed_out(signum, frame):
    raise TimeoutError("Benchmark timed out")


def main():
    signal.signal(signal.SIGALRM, timed_out)
    Path("report/inc").mkdir(parents=True, exist_ok=True)

    with open("report/inc/stats.txt", "w", encoding="utf-8") as stats:
        header = "experiment clients bytes repeat messages seconds messages/s ms/message"
        print(header, file=stats)
        print(header)

        cases = [("size", 2, size) for size in SIZES]
        cases += [("clients", clients, 256) for clients in CLIENTS]

        for experiment, clients, size in cases:
            for repeat in range(1, REPEATS + 1):
                elapsed, speed, latency = run(clients, size)
                row = (f"{experiment} {clients} {size} {repeat} {MESSAGES} "
                       f"{elapsed:.6f} {speed:.2f} {latency:.6f}")

                print(row, file=stats, flush=True)
                print(row, flush=True)


if __name__ == "__main__":
    main()
