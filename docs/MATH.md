# Mathematical Formulation & Numerical Methods

This document provides an approachable derivation and discretization reference for the **2D incompressible Eulerian fluid solver** in INKFLOW.

---

## 1. Governing Equations

An incompressible, viscous, constant-density Newtonian fluid is described by the **Navier–Stokes equations**:

**Momentum conservation:**

$$\frac{\partial \mathbf{u}}{\partial t} + (\mathbf{u} \cdot \nabla)\mathbf{u} = -\frac{1}{\rho}\nabla p + \nu \nabla^2 \mathbf{u} + \mathbf{f}$$

**Incompressibility (conservation of mass for constant $\rho$):**

$$\nabla \cdot \mathbf{u} = 0$$

**Passive scalar (dye) transport:**

$$\frac{\partial c}{\partial t} + (\mathbf{u} \cdot \nabla)c = \kappa \nabla^2 c + s$$

| Symbol | Meaning |
| :--- | :--- |
| $\mathbf{u} = (u, v)$ | 2D velocity vector field |
| $p$ | Scalar pressure field |
| $\rho$ | Constant fluid density |
| $\nu$ | Kinematic viscosity |
| $\mathbf{f}$ | External force density (mouse splats, vorticity confinement) |
| $c$ | Dye concentration (RGB or scalar density) |
| $\kappa$ | Dye diffusivity |
| $s$ | Dye source term |

---

## 2. Operator Splitting (Stable Fluids)

Directly solving the coupled system is expensive. Following Jos Stam's **Stable Fluids** method, each timestep $\Delta t$ is split into independent sub-steps:

1. **Force & Source Injection**: $\mathbf{u} \leftarrow \mathbf{u} + \Delta t \, \mathbf{f}$
2. **Vorticity Confinement** *(optional)*: inject small-scale rotational force
3. **Diffusion**: solve $(I - \nu \Delta t \nabla^2)\mathbf{u}^* = \mathbf{u}$
4. **Projection**: enforce $\nabla \cdot \mathbf{u}^{n+1} = 0$
5. **Advection**: transport $\mathbf{u}$ and $c$ along $\mathbf{u}$
6. **Boundary Conditions**: enforce walls and obstacles

---

## 3. Semi-Lagrangian Advection

Explicit forward advection can blow up when fluid travels more than one grid cell per timestep. **Semi-Lagrangian advection** traces *backward* along the velocity field from each cell center $\mathbf{x}$:

$$\mathbf{x}_{\text{prev}} = \mathbf{x} - \Delta t \, \mathbf{u}(\mathbf{x})$$

The new value is sampled at $\mathbf{x}_{\text{prev}}$ using bilinear interpolation of the previous grid:

$$q^{n+1}(\mathbf{x}) = \text{bilerp}\big(q^n, \mathbf{x}_{\text{prev}}\big)$$

- **Advantage**: Unconditionally stable for any CFL number $\text{CFL} = \frac{\|\mathbf{u}\| \Delta t}{h}$.
- **Trade-off**: Bilinear interpolation introduces first-order **numerical diffusion**, gradually smoothing sharp gradients and small vortices.

---

## 4. Implicit Diffusion

Explicit diffusion ($\mathbf{u}^* = \mathbf{u} + \nu \Delta t \nabla^2 \mathbf{u}$) is only stable for very small timesteps ($\Delta t \le \frac{h^2}{4\nu}$). Using backward Euler yields the linear system:

$$(I - \alpha \nabla^2)\mathbf{u}^* = \mathbf{u}, \qquad \alpha = \nu \Delta t$$

With the 5-point discrete Laplacian on a uniform grid of spacing $h$:

$$u_{i,j}^* = \frac{u_{i,j} + \frac{\alpha}{h^2}\left(u_{i-1,j}^* + u_{i+1,j}^* + u_{i,j-1}^* + u_{i,j+1}^*\right)}{1 + \frac{4\alpha}{h^2}}$$

This is strictly diagonally dominant and solved stably with iterative relaxation.

---

## 5. Helmholtz–Hodge Projection (Incompressibility)

Any sufficiently smooth vector field $\mathbf{w}$ decomposes uniquely into a divergence-free component and the gradient of a scalar potential:

$$\mathbf{w} = \mathbf{u} + \nabla p, \qquad \nabla \cdot \mathbf{u} = 0$$

Taking the divergence of both sides yields the **Poisson equation** for pressure:

$$\nabla^2 p = \nabla \cdot \mathbf{w}$$

Once $p$ is computed, subtracting its gradient projects $\mathbf{w}$ onto the space of incompressible fields:

$$\mathbf{u} = \mathbf{w} - \nabla p$$

### Discrete Divergence (Central Differences)

$$(\nabla \cdot \mathbf{w})_{i,j} = \frac{w^x_{i+1,j} - w^x_{i-1,j}}{2h} + \frac{w^y_{i,j+1} - w^y_{i,j-1}}{2h}$$

### Jacobi vs. Gauss–Seidel Relaxation

**Jacobi iteration** updates all cells simultaneously using the previous iteration $p^{(k)}$:

$$p_{i,j}^{(k+1)} = \frac{p_{i-1,j}^{(k)} + p_{i+1,j}^{(k)} + p_{i,j-1}^{(k)} + p_{i,j+1}^{(k)} - h^2 (\nabla \cdot \mathbf{w})_{i,j}}{4}$$

- **Jacobi**: Embarrassingly parallel (ideal for GPU FBO ping-pong), requires no write ordering, converges more slowly.
- **Gauss–Seidel**: Updates in-place so neighbors immediately see newer values (roughly $2\times$ faster convergence on CPU), but has sequential data dependencies.

---

## 6. Vorticity Confinement

To counteract numerical damping of small swirls, we compute the 2D scalar vorticity (curl):

$$\omega = \frac{\partial v}{\partial x} - \frac{\partial u}{\partial y}$$

Then form the normalized gradient of $|\omega|$, pointing toward vortex centers:

$$\mathbf{N} = \frac{\nabla |\omega|}{\|\nabla |\omega|\| + \epsilon}$$

and apply the confinement force:

$$\mathbf{f}_{\text{conf}} = \varepsilon_{\text{vort}} \, h \, (\mathbf{N} \times \omega)$$

where $\varepsilon_{\text{vort}}$ controls the swirl strength.

---

## 7. Boundary Conditions

- **Outer walls & solid obstacles (no-slip / zero normal velocity)**: Velocity components are negated or zeroed at solid boundaries to prevent fluid leakage.
- **Pressure (Neumann)**: $\frac{\partial p}{\partial n} = 0$, implemented by copying the adjacent interior fluid cell's pressure into the boundary cell during relaxation.

---

## 8. Stability, CFL Condition & Limitations

- **Unconditional stability** of semi-Lagrangian advection and implicit diffusion prevents catastrophic blow-ups even at large $\Delta t$, though **accuracy** still improves when $\text{CFL} = \frac{\|\mathbf{u}\|_{\max} \Delta t}{h} \lesssim 1$.
- **Residual divergence**: Truncating Jacobi relaxation at a fixed iteration count (e.g., 20–80) leaves small compressibility errors, especially near sharp obstacles and strong jets.
- **Collocated grid**: Storing $(u, v)$ and $p$ at the same cell center is simple and memory-friendly, though it can admit mild checkerboard pressure modes compared to a staggered MAC grid.
