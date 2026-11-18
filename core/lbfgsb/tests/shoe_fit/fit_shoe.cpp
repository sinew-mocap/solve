// SPDX-License-Identifier: MIT
//
// Rigid shoe fit with sinew-mocap/solve's in-guest L-BFGS-B (core/lbfgsb/guest/drape/lbfgsb.cpp over vec_cpu.cpp), the bounded solver cage refit and drape share.
// One shoe moves as a RIGID body (3 translations in cm, 3 rotations in degrees, about a pivot) so the foot no longer clips through it.
//
//   fit_shoe <foot.f32> <shoe_verts.f32> <shoe_tris.i32> <pivot x y z> <out.txt>
//
// The foot (N x 3 float32, metres) is tested against the shoe: from each foot vertex, rays along +x, -x, +z and -z in the shoe's own frame; the first
// triangle hit within 6 cm that FACES the vertex (the ray runs against its outward normal) means the vertex is outside the shell by that distance.
// The objective is the sum of pseudo-Huber of those depths (cm) plus LAMBDA times the squared move, so the smallest move that clears the foot wins.
// The gradient is central differences, the only part not from the solver. Bounds: translation +-3 cm (up and down +-1.5 cm), rotation +-6 degrees.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "lbfgsb.h"
#include "vec_cpu.h"

struct V3 {
	double x, y, z;
};
static V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static std::vector<V3> foot, shoe;
static std::vector<int> tri;
static std::vector<V3> e1, e2, fnrm;
static V3 pivot;
static const double LAMBDA = 0.02;

template <class T> static std::vector<T> readAll(const char *path) {
	std::ifstream f(path, std::ios::binary);
	f.seekg(0, std::ios::end);
	size_t n = f.tellg();
	f.seekg(0);
	std::vector<T> v(n / sizeof(T));
	f.read((char *)v.data(), v.size() * sizeof(T));
	return v;
}

// First front-facing hit along d from p (shoe frame): depth in metres, or -1.
static double firstFacing(V3 p, V3 d) {
	double best = 1e9;
	bool facing = false;
	for (size_t t = 0; t < tri.size() / 3; ++t) {
		V3 h = cross(d, e2[t]);
		double a = dot(e1[t], h);
		if (std::fabs(a) < 1e-12) continue;
		double inv = 1.0 / a;
		V3 s = sub(p, shoe[tri[t * 3]]);
		double u = dot(s, h) * inv;
		if (u < 0 || u > 1) continue;
		V3 q = cross(s, e1[t]);
		double v = dot(d, q) * inv;
		if (v < 0 || u + v > 1) continue;
		double tt = dot(e2[t], q) * inv;
		if (tt > 1e-6 && tt < best) {
			best = tt;
			facing = dot(fnrm[t], d) < 0;
		}
	}
	return (facing && best < 0.06) ? best : -1.0;
}

// x = tx ty tz (cm), rx ry rz (deg). The shoe moves by R (p - pivot) + pivot + t, so the foot is taken by the inverse into the shoe's frame.
static V3 rotInv(V3 v, double rx, double ry, double rz) {
	// R = Rz Ry Rx; inverse applies Rx^T then Ry^T then Rz^T.
	double cx = std::cos(rx), sx = std::sin(rx), cy = std::cos(ry), sy = std::sin(ry), cz = std::cos(rz), sz = std::sin(rz);
	V3 a = {v.x * cz + v.y * sz, -v.x * sz + v.y * cz, v.z};
	V3 b = {a.x * cy - a.z * sy, a.y, a.x * sy + a.z * cy};
	return {b.x, b.y * cx + b.z * sx, -b.y * sx + b.z * cx};
}
static double objective(const float *x) {
	const double D2R = M_PI / 180.0;
	V3 t = {x[0] * 0.01, x[1] * 0.01, x[2] * 0.01};
	double f = 0;
	for (const V3 &p : foot) {
		V3 q = sub(sub(p, pivot), t);
		q = rotInv(q, x[3] * D2R, x[4] * D2R, x[5] * D2R);
		q = {q.x + pivot.x, q.y + pivot.y, q.z + pivot.z};
		static const V3 dirs[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
		for (const V3 &d : dirs) {
			double depth = firstFacing(q, d) * 100.0; // cm
			if (depth > 0) f += std::sqrt(1.0 + depth * depth) - 1.0;
		}
	}
	for (int i = 0; i < 6; ++i) f += LAMBDA * x[i] * x[i];
	return f;
}
// How many foot vertices are outside (a ray meets the shell face-on) and the deepest one, cm.
static void stats(const float *x, int &count, double &deepest) {
	const double D2R = M_PI / 180.0;
	V3 t = {x[0] * 0.01, x[1] * 0.01, x[2] * 0.01};
	count = 0;
	deepest = 0;
	for (const V3 &p : foot) {
		V3 q = sub(sub(p, pivot), t);
		q = rotInv(q, x[3] * D2R, x[4] * D2R, x[5] * D2R);
		q = {q.x + pivot.x, q.y + pivot.y, q.z + pivot.z};
		static const V3 dirs[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
		double worst = 0;
		for (const V3 &d : dirs) worst = std::max(worst, firstFacing(q, d) * 100.0);
		if (worst > 0) ++count;
		deepest = std::max(deepest, worst);
	}
}
static void gradient(const float *x, float *g, const float *lb, const float *ub) {
	float xp[6];
	for (int i = 0; i < 6; ++i) xp[i] = x[i];
	for (int i = 0; i < 6; ++i) {
		float h = i < 3 ? 0.1f : 0.3f; // 1 mm, 0.3 degrees
		float hi = std::min(x[i] + h, ub[i]), lo = std::max(x[i] - h, lb[i]);
		xp[i] = hi;
		double fh = objective(xp);
		xp[i] = lo;
		double fl = objective(xp);
		xp[i] = x[i];
		g[i] = hi > lo ? float((fh - fl) / (hi - lo)) : 0.f;
	}
}

int main(int argc, char **argv) {
	if (argc < 8) {
		std::fprintf(stderr, "usage: %s <foot.f32> <shoe.f32> <tris.i32> px py pz <out.txt>\n", argv[0]);
		return 2;
	}
	auto fv = readAll<float>(argv[1]), sv = readAll<float>(argv[2]);
	tri = readAll<int>(argv[3]);
	for (size_t i = 0; i + 2 < fv.size(); i += 3) foot.push_back({fv[i], fv[i + 1], fv[i + 2]});
	for (size_t i = 0; i + 2 < sv.size(); i += 3) shoe.push_back({sv[i], sv[i + 1], sv[i + 2]});
	pivot = {atof(argv[4]), atof(argv[5]), atof(argv[6])};
	for (size_t t = 0; t < tri.size() / 3; ++t) {
		V3 a = shoe[tri[t * 3]], b = shoe[tri[t * 3 + 1]], c = shoe[tri[t * 3 + 2]];
		e1.push_back(sub(b, a));
		e2.push_back(sub(c, a));
		V3 n = cross(e1.back(), e2.back());
		double l = std::sqrt(dot(n, n)) + 1e-18;
		fnrm.push_back({n.x / l, n.y / l, n.z / l});
	}
	const int N = 6;
	float x0[N] = {0, 0, 0, 0, 0, 0}, lb[N] = {-3, -1.5f, -3, -6, -6, -6}, ub[N] = {3, 1.5f, 3, 6, 6, 6}, x[N], g[N];
	double f0 = objective(x0);
	VecCpu v;
	Lbfgsb solver(v);
	LbfgsbParams p;
	p.max_iterations = 60;
	p.epsilon = 1e-4;
	Lbfgsb::Status st = solver.start(N, x0, lb, ub, p);
	std::vector<float> xv(N);
	for (int guard = 0; guard < 10000; ++guard) {
		if (st == Lbfgsb::NEED_EVAL || st == Lbfgsb::TRY) {
			solver.readX(xv);
			double f = objective(xv.data());
			gradient(xv.data(), g, lb, ub);
			solver.setGradient(g);
			st = solver.next(f);
		} else if (st == Lbfgsb::ACCEPT || st == Lbfgsb::BUSY) {
			st = solver.next();
		} else
			break;
	}
	solver.readX(xv);
	double f1 = objective(xv.data());
	std::FILE *o = std::fopen(argv[7], "w");
	std::fprintf(o, "%.5f %.5f %.5f %.5f %.5f %.5f\n", xv[0], xv[1], xv[2], xv[3], xv[4], xv[5]);
	std::fclose(o);
	int c0, c1;
	double d0, d1;
	stats(x0, c0, d0);
	stats(xv.data(), c1, d1);
	std::printf("vertices outside the shell: %d (deepest %.2f cm) -> %d (deepest %.2f cm)\n", c0, d0, c1, d1);
	std::printf("f %.4f -> %.4f, %d iterations, %d evaluations, %s | move cm %.2f %.2f %.2f, rotation deg %.2f %.2f %.2f\n", f0, f1, solver.iterations(), solver.nfev(),
			solver.reason().empty() ? Lbfgsb::status_name(st) : solver.reason().c_str(), xv[0], xv[1], xv[2], xv[3], xv[4], xv[5]);
	return 0;
}
