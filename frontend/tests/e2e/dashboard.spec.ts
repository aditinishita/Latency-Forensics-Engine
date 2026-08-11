import { expect, test, type APIRequestContext, type Page } from '@playwright/test';
import { mkdir, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { performance } from 'node:perf_hooks';

const API_BASE = (process.env.API_BASE ?? 'http://localhost:8000/api/v1').replace(/\/$/, '');
const TAB_LABELS = ['Live Dashboard', 'Degradation', 'Kernel Evidence', 'Latency', 'Spikes', 'Microstructure', 'Compare'];

type PerfSample = {
  name: string;
  ms: number;
  project: string;
  viewport?: string;
};

type RunRow = {
  run_id: number;
  status: string;
  config_name?: string;
};

async function latestCompletedRun(request: APIRequestContext, requireSpikes = false): Promise<number> {
  const res = await request.get(`${API_BASE}/runs?limit=50`);
  expect(res.ok(), `GET ${API_BASE}/runs must succeed`).toBeTruthy();
  const runs = (await res.json()) as RunRow[];
  const completedRuns = runs.filter((run) => run.status === 'complete');
  if (requireSpikes) {
    for (const run of completedRuns) {
      const spikeRes = await request.get(`${API_BASE}/runs/${run.run_id}/spikes?limit=1`);
      if (!spikeRes.ok()) continue;
      const spikes = (await spikeRes.json()) as { total_spikes?: number };
      if ((spikes.total_spikes ?? 0) > 0) return run.run_id;
    }
  }
  const complete = completedRuns[0] ?? runs[0];
  expect(complete?.run_id, 'at least one run must exist before browser validation').toBeTruthy();
  return complete.run_id;
}

async function setEvidenceRun(page: Page, runId: number) {
  const input = page.getByRole('textbox').first();
  await input.click();
  await input.press(process.platform === 'darwin' ? 'Meta+A' : 'Control+A');
  await input.press('Backspace');
  await input.type(String(runId));
  await expect(input).toHaveValue(String(runId));
  await input.press('Enter');
  await expect(input).toHaveValue(String(runId));
}

async function timed<T>(samples: PerfSample[], page: Page, name: string, action: () => Promise<T>): Promise<T> {
  const started = performance.now();
  const result = await action();
  const ms = Math.round((performance.now() - started) * 10) / 10;
  const viewport = page.viewportSize();
  samples.push({
    name,
    ms,
    project: test.info().project.name,
    viewport: viewport ? `${viewport.width}x${viewport.height}` : undefined,
  });
  return result;
}

async function openTab(page: Page, label: string, samples: PerfSample[]) {
  await timed(samples, page, `tab_switch_${label.toLowerCase().replace(/\W+/g, '_')}`, async () => {
    await page.getByRole('button', { name: label, exact: true }).click();
    await page.waitForTimeout(350);
  });
}

async function assertNoHorizontalOverflow(page: Page) {
  const overflow = await page.evaluate(() => (
    document.documentElement.scrollWidth - document.documentElement.clientWidth
  ));
  expect(overflow, 'dashboard should not create large horizontal overflow').toBeLessThanOrEqual(32);
}

async function assertChartsHaveDrawnMarks(page: Page) {
  await expect(page.locator('.recharts-wrapper').first()).toBeVisible();
  const chartStats = await page.evaluate(() => Array.from(document.querySelectorAll('.recharts-wrapper')).map((chart) => {
    const box = chart.getBoundingClientRect();
    const marks = chart.querySelectorAll([
      'path.recharts-rectangle',
      '.recharts-bar-rectangle path',
      'path.recharts-line-curve',
      'circle.recharts-dot',
      'path[stroke]:not([stroke="none"])',
      'path[fill]:not([fill="none"])',
    ].join(',')).length;
    return { width: box.width, height: box.height, marks };
  }));

  expect(chartStats.length, 'at least one Recharts chart should exist').toBeGreaterThan(0);
  expect(chartStats.some((chart) => chart.width > 100 && chart.height > 80), 'charts should have usable dimensions').toBeTruthy();
  expect(chartStats.some((chart) => chart.marks > 0), 'charts should render visible SVG marks').toBeTruthy();
}

async function assertSectionHasSvgMarks(page: Page, heading: string) {
  const section = page.locator('div', { has: page.getByRole('heading', { name: heading }) }).first();
  await expect(section).toBeVisible();
  const marks = await section.evaluate((node) => node.querySelectorAll([
    'path.recharts-rectangle',
    '.recharts-bar-rectangle path',
    'path.recharts-line-curve',
    'circle.recharts-dot',
    'path[stroke]:not([stroke="none"])',
    'path[fill]:not([fill="none"])',
  ].join(',')).length);
  expect(marks, `${heading} should render visible SVG marks`).toBeGreaterThan(0);
}

async function assertP99ComponentBarsVisible(page: Page) {
  const section = page.locator('div', { has: page.getByRole('heading', { name: 'p99 Component Breakdown' }) }).first();
  await expect(section).toBeVisible();
  const visibleBars = await section.evaluate((node) => Array.from(node.querySelectorAll('path.recharts-rectangle, .recharts-bar-rectangle path')).filter((el) => {
    const box = (el as SVGGraphicsElement).getBBox();
    return box.width > 0 && box.height > 0;
  }).length);
  expect(visibleBars, 'p99 component breakdown should have visible bar geometry').toBeGreaterThan(0);
}

async function writePerfArtifact(samples: PerfSample[], consoleErrors: string[]) {
  const repoRoot = path.resolve(__dirname, '../../..');
  const outDir = path.join(repoRoot, 'artifacts', 'browser');
  await mkdir(outDir, { recursive: true });
  const payload = {
    captured_at: new Date().toISOString(),
    api_base: API_BASE,
    samples,
    console_errors: consoleErrors,
  };
  await writeFile(path.join(outDir, 'latest-performance.json'), JSON.stringify(payload, null, 2));
  await test.info().attach('dashboard-performance.json', {
    body: JSON.stringify(payload, null, 2),
    contentType: 'application/json',
  });
}

async function waitForCompletedRun(request: APIRequestContext, configName: string, timeoutMs = 60_000): Promise<number> {
  const deadline = performance.now() + timeoutMs;
  while (performance.now() < deadline) {
    const res = await request.get(`${API_BASE}/runs?limit=50`);
    if (res.ok()) {
      const runs = (await res.json()) as RunRow[];
      const completed = runs.find((run) => run.config_name === configName && run.status === 'complete');
      if (completed) return completed.run_id;
    }
    await new Promise((resolve) => setTimeout(resolve, 1_000));
  }
  throw new Error(`Timed out waiting for ${configName} to persist as complete`);
}

test.describe('dashboard browser regression', () => {
  const consoleErrors: string[] = [];
  const perfSamples: PerfSample[] = [];

  test.beforeEach(async ({ page }) => {
    consoleErrors.length = 0;
    perfSamples.length = 0;
    page.on('console', (msg) => {
      if (msg.type() === 'error') consoleErrors.push(msg.text());
    });
    page.on('pageerror', (err) => consoleErrors.push(err.message));
  });

  test.afterEach(async () => {
    await writePerfArtifact(perfSamples, consoleErrors);
    expect(consoleErrors, 'browser console must remain free of errors').toEqual([]);
  });

  test('tabs, evidence pinning, charts, and mobile layout stay coherent', async ({ page, request }) => {
    const runId = await latestCompletedRun(request, true);

    await timed(perfSamples, page, 'initial_dashboard_load', async () => {
      await page.goto('/');
      await expect(page.getByText('Latency Forensics Engine')).toBeVisible();
    });

    await setEvidenceRun(page, runId);

    for (const label of TAB_LABELS) {
      await openTab(page, label, perfSamples);
      await assertNoHorizontalOverflow(page);
    }

    await openTab(page, 'Latency', perfSamples);
    await expect(page.getByText('Latency Distribution')).toBeVisible();
    await expect(page.getByText('p99 Component Breakdown')).toBeVisible();
    for (const label of ['Decode', 'Queue', 'Book/Match', 'Risk', 'Publish', 'System']) {
      await expect(page.getByText(label, { exact: false }).first()).toBeVisible();
    }
    await timed(perfSamples, page, 'latency_chart_render', async () => assertChartsHaveDrawnMarks(page));
    await timed(perfSamples, page, 'p99_component_bar_render', async () => assertP99ComponentBarsVisible(page));

    await openTab(page, 'Kernel Evidence', perfSamples);
    await expect(page.getByText('Kernel Evidence Correlation')).toBeVisible();
    if (await page.getByText('Stored Run Timeline').isVisible()) {
      const bodyText = (await page.textContent('body')) ?? '';
      if (!bodyText.includes('No kernel evidence was collected')) {
        await assertSectionHasSvgMarks(page, 'PSI / Scheduler Pressure');
      }
    }

    await openTab(page, 'Microstructure', perfSamples);
    await expect(page.getByText('Microstructure View')).toBeVisible();
    const bodyText = (await page.textContent('body')) ?? '';
    if (bodyText.includes('No microstructure evidence was collected')) {
      await expect(page.getByText(/No microstructure evidence was collected/)).toBeVisible();
    } else {
      await expect(page.locator('body')).toContainText('Spread source');
      await assertChartsHaveDrawnMarks(page);
    }

    await openTab(page, 'Degradation', perfSamples);
    await expect(page.getByText(`Evidence run #${runId}`)).toBeVisible();

    await openTab(page, 'Compare', perfSamples);
    await page.getByRole('button', { name: 'Compare', exact: true }).last().click();
    await expect(page.getByText('Spike Class Breakdown')).toBeVisible();
    const compareText = (await page.textContent('body')) ?? '';
    if (compareText.includes('Spike count unchanged by 0 events.')) {
      await expect(page.getByText('No spike classes observed in either run.')).toBeVisible();
    }

    await openTab(page, 'Live Dashboard', perfSamples);
    await expect(page.getByText(`Evidence Run:`)).toBeVisible();
    await expect(page.locator('body')).toContainText(`#${runId}`);
  });

  test('live run launch keeps evidence pinned and records completion-to-ui latency', async ({ page, request }) => {
    const pinnedRunId = await latestCompletedRun(request);
    await page.goto('/');
    await setEvidenceRun(page, pinnedRunId);

    const configName = `pw_live_${Date.now()}`;
    const launchStarted = performance.now();
    const launch = await request.post(`${API_BASE}/runs`, {
      data: {
        seed: 777,
        num_orders: 600,
        cancel_ratio: 0.15,
        price_stddev: 1.0,
        config_name: configName,
        core_id: 2,
        regime: 'normal',
        sweep_policy: 'baseline',
        mode: 'baseline',
        risk_enabled: true,
        runs: 1,
        warmups: 0,
      },
    });
    expect(launch.ok(), 'active run launch should succeed').toBeTruthy();
    perfSamples.push({ name: 'api_run_launch_ack', ms: Math.round((performance.now() - launchStarted) * 10) / 10, project: test.info().project.name });

    await openTab(page, 'Live Dashboard', perfSamples);
    await expect(page.getByText(`Evidence Run:`)).toBeVisible();
    await expect(page.locator('body')).toContainText(`#${pinnedRunId}`);

    const completionStarted = performance.now();
    const completedRunId = await waitForCompletedRun(request, configName);

    const completionMs = Math.round((performance.now() - completionStarted) * 10) / 10;
    perfSamples.push({ name: 'run_launch_to_persisted_complete', ms: completionMs, project: test.info().project.name });

    const uiUpdateStarted = performance.now();
    await expect.poll(async () => (await page.textContent('body')) ?? '', {
      timeout: 20_000,
      message: 'live dashboard should receive SSE or history update after completion',
    }).toContain(`Run: #${completedRunId}`);
    perfSamples.push({
      name: 'run_completion_to_ui_update',
      ms: Math.round((performance.now() - uiUpdateStarted) * 10) / 10,
      project: test.info().project.name,
    });

    await expect(page.getByText(`Evidence Run:`)).toBeVisible();
    await expect(page.locator('body')).toContainText(`#${pinnedRunId}`);
  });
});
