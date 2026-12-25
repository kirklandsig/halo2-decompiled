/* port/compat/console_results/unit_aim.h: two functions of other files that a unit's aim calls, for unit_aim.cpp
   and unit_aim_limits.cpp. */

vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v)
{
	angles->i = (real)atan2(v->j, v->i);
	angles->j = (real)atan2(v->k, sqrt(v->j * v->j + v->i * v->i));
	return angles;
}

real vector3f_normalize_get_length(vector3f *v)
{
	real length = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
	real inverse = 1.0f / length;

	v->i *= inverse;
	v->j *= inverse;
	v->k *= inverse;
	return length;
}
